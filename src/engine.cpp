#include "engine.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <charconv>
#include <string_view>
#include <cstdlib>
#include <iomanip>
#include <limits>
#include <mutex>
#include <random>
#include <regex>
#include <sstream>
#include <system_error>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif
namespace geo {
namespace {
const std::map<std::string,std::string> outputs={
 {"MP4","mp4"},{"MKV","mkv"},{"MOV","mov"},{"WebM","webm"},{"AVI","avi"},
 {"MP3","mp3"},{"M4A (AAC)","m4a"},{"FLAC","flac"},{"WAV","wav"},{"OGG (Vorbis)","ogg"},{"Opus","opus"},
 {"JPEG","jpg"},{"PNG","png"},{"WebP","webp"},{"BMP","bmp"},{"TIFF","tiff"},{"GIF (animated)","gif"}};
const std::map<std::string,std::vector<std::string>> compat={
 {"MP4",{"H.264","H.265","AV1"}},{"MKV",{"H.264","H.265","AV1","VP9","FFV1 (lossless)"}},
 {"MOV",{"H.264","H.265"}},{"WebM",{"VP9","AV1"}},{"AVI",{"H.264","MPEG-4"}}};
const std::map<std::string,std::string> cpu={{"H.264","libx264"},{"H.265","libx265"},{"AV1","libsvtav1"},
 {"VP9","libvpx-vp9"},{"FFV1 (lossless)","ffv1"},{"MPEG-4","mpeg4"}};
const std::map<std::string,std::vector<std::string>> gpu={
 {"H.264",{"h264_nvenc","h264_qsv","h264_amf"}},{"H.265",{"hevc_nvenc","hevc_qsv","hevc_amf"}},
 {"AV1",{"av1_nvenc","av1_qsv","av1_amf"}},{"VP9",{"vp9_qsv"}},{"FFV1 (lossless)",{}},{"MPEG-4",{}}};
const std::set<std::string> audioOutputs={"MP3","M4A (AAC)","FLAC","WAV","OGG (Vorbis)","Opus"};
const std::set<std::string> inputs={".mp4",".mkv",".mov",".webm",".avi",".m4v",".mpg",".mpeg",".wmv",".flv",".ts",".mts",".m2ts",".3gp",".ogv",".vob",".mp3",".wav",".flac",".m4a",".aac",".ogg",".opus",".wma",".aiff",".aif",".ac3",".mka",".jpg",".jpeg",".png",".webp",".bmp",".tif",".tiff",".gif",".avif"};
void add(Args& a,std::initializer_list<std::string> x){a.insert(a.end(),x.begin(),x.end());}
std::string lower(std::string s){for(auto& c:s)if(c>='A'&&c<='Z')c=char(c+32);return s;}
std::string trim(std::string s){auto b=s.find_first_not_of(" \t\r\n");if(b==s.npos)return {};return s.substr(b,s.find_last_not_of(" \t\r\n")-b+1);}
std::string unquote(std::string s){s=trim(s);if(s.size()>=2&&s.front()=='"'&&s.back()=='"')s=s.substr(1,s.size()-2);return s;}
double number(const std::string& s){try{auto d=std::stod(s);return std::isfinite(d)?d:0;}catch(...){return 0;}}
double fraction(const std::string& s){auto p=s.find('/');if(p==s.npos)return number(s);auto d=number(s.substr(p+1));return d>0?number(s.substr(0,p))/d:0;}
std::string decimal(double d){std::ostringstream s;s<<std::fixed<<std::setprecision(4)<<d;return s.str();}
// Prefer a measured cadence over a nominal WebM timestamp clock (often
// 1000/1). Select a conventional CFR only when the native QSV encode rejects
// the initial frame rate, respecting the user's explicit FPS ceiling.
double qsvRetryFps(const Media& m,const Settings& s){
    double source=m.measuredFps>0?m.measuredFps:m.fps;
    if(!std::isfinite(source)||source<1||source>120)source=30;
    if(s.fps>0)source=std::min(source,s.fps);
    const std::array<double,10> rates={5,10,12,15,20,24,25,30,50,60};
    double best=0;
    for(double rate:rates){
        if(s.fps>0&&rate>s.fps)continue;
        if(best==0||std::abs(rate-source)<std::abs(best-source))best=rate;
    }
    return best>0?best:std::min(source,30.);
}
std::string uniqueId(){
    static thread_local std::mt19937_64 gen(std::random_device{}());
    std::ostringstream o;o<<std::hex<<gen()<<gen();return o.str();
}
std::string errorTail(const ProcessResult& r){if(r.timedOut)return "Process timed out";auto t=trim(r.output);return t.empty()?"Exit code "+std::to_string(r.code):t.substr(t.size()>2400?t.size()-2400:0);}
std::string filters(const Media&m,const Settings&s,bool even){
    std::vector<std::string> f;
    if(s.height&&m.height>s.height)f.push_back("scale=-2:"+std::to_string(std::max(2,s.height/2*2))+":flags=lanczos");
    else if(even&&(m.width%2||m.height%2))f.push_back("pad=ceil(iw/2)*2:ceil(ih/2)*2");
    if(s.fps&&(!m.fps||m.fps>s.fps))f.push_back("fps="+decimal(s.fps));
    std::string x;for(auto& v:f){if(!x.empty())x+=",";x+=v;}return x;
}
fs::path destination(const Media&m,const Settings&s){
    auto dir=s.sameFolder?m.path.parent_path():fs::absolute(s.outputFolder);
    fs::create_directories(dir);
    auto base=utf8(m.path.stem())+"_converted",ext="."+outputs.at(s.output);
    for(int i=1;;++i){auto p=dir/path8(base+(i==1?"":"_"+std::to_string(i))+ext);if(!fs::exists(p)&&p!=m.path)return p;}
}
struct TempSet {
    std::vector<fs::path> paths;
    ~TempSet(){for(auto&p:paths){std::error_code ec;fs::remove_all(p,ec);}}
    fs::path add(fs::path p){paths.push_back(p);return p;}
};
void publish(const fs::path& temp,const fs::path& dest){
#ifdef _WIN32
    if(!MoveFileW(temp.c_str(),dest.c_str()))throw Error("Output publish failed (Windows error "+std::to_string(GetLastError())+"). Existing files were not overwritten.");
#else
    std::error_code ec;fs::create_hard_link(temp,dest,ec);
    if(ec){if(!fs::copy_file(temp,dest,fs::copy_options::none,ec))throw Error("Unable to publish output without overwriting: "+ec.message());}
    fs::remove(temp,ec);
#endif
}
}
const std::map<std::string,std::string>& formats(){return outputs;}
const std::map<std::string,std::vector<std::string>>& compatibility(){return compat;}
bool isVideo(const std::string& f){return compat.contains(f);}
bool isAudio(const std::string& f){return audioOutputs.contains(f);}
bool supportedInput(const fs::path&p){return inputs.contains(lower(utf8(p.extension())));}
std::string bytes(uintmax_t n){double d=static_cast<double>(n);const char* units[]={"B","KiB","MiB","GiB","TiB"};int i=0;while(d>=1024&&i<4){d/=1024;++i;}std::ostringstream o;o<<std::fixed<<std::setprecision(i?1:0)<<d<<" "<<units[i];return o.str();}
std::string timeText(double s){if(!std::isfinite(s)||s<0)return "--:--:--";auto n=static_cast<long long>(s);std::ostringstream o;o<<std::setfill('0')<<std::setw(2)<<n/3600<<":"<<std::setw(2)<<n/60%60<<":"<<std::setw(2)<<n%60;return o.str();}
Tools findTools(const fs::path& custom,const fs::path& application){
#ifdef _WIN32
    const auto executable="ffmpeg.exe",probe="ffprobe.exe";const char sep=';';
#else
    const auto executable="ffmpeg",probe="ffprobe";const char sep=':';
#endif
    std::vector<fs::path> roots;
    if(!custom.empty())roots.push_back(fs::is_regular_file(custom)?custom.parent_path():custom);
    if(!application.empty())for(auto p:{application,application/"bin",application/"tools"/"ffmpeg",application.parent_path()/"tools"/"ffmpeg"})roots.push_back(p);
#ifdef _WIN32
    if(auto p=_wgetenv(L"LOCALAPPDATA"))roots.push_back(fs::path(p)/"Microsoft"/"WinGet"/"Links");
    if(auto p=_wgetenv(L"PATH")){std::wstringstream ss(p);std::wstring x;while(std::getline(ss,x,L';'))if(!x.empty())roots.emplace_back(x);}
#else
    if(auto p=std::getenv("PATH")){std::stringstream ss(p);std::string x;while(std::getline(ss,x,sep))if(!x.empty())roots.push_back(path8(x));}
#endif
    for(auto&r:roots){
        std::error_code ec;
        if(fs::is_regular_file(r/executable,ec)&&fs::is_regular_file(r/probe,ec))return{fs::absolute(r/executable),fs::absolute(r/probe)};
    }
    throw Error("FFmpeg and FFprobe not found. Select a bin folder containing both executables.");
}
void validate(const Settings&s){
    if(!outputs.contains(s.output))throw Error("Unsupported output format");
    if(isVideo(s.output)&&s.mode!="Remux"&&std::find(compat.at(s.output).begin(),compat.at(s.output).end(),s.codec)==compat.at(s.output).end())throw Error("Incompatible video codec");
    if(s.mode!="Quality"&&s.mode!="Target size"&&s.mode!="Remux")throw Error("Invalid conversion mode");
    if(!isVideo(s.output)&&s.mode!="Quality")throw Error("Target size and remux apply only to video output");
    if(s.mode=="Remux"&&(s.height||s.fps))throw Error("Remux cannot resize video or change FPS");
    if(s.mode=="Target size"&&s.codec=="FFV1 (lossless)")throw Error("Lossless FFV1 cannot promise a fixed output size");
    if(s.quality<0||s.quality>51||s.audioKbps<16||s.audioKbps>512||s.height<0||!std::isfinite(s.fps)||s.fps<0)throw Error("Invalid quality, bitrate, height or FPS");
    if(!std::isfinite(s.reduction)||!std::isfinite(s.targetMiB)||s.reduction<0||s.reduction>=100||s.targetMiB<0||s.targetMiB>1e7||s.attempts<1||s.attempts>6)throw Error("Invalid size constraint");
    if(s.mode=="Target size"&&!s.reduction&&!s.targetMiB)throw Error("Supply a reduction or absolute size cap");
    if(!s.sameFolder&&s.outputFolder.empty())throw Error("Select an output folder");
}
Engine::Engine(Tools t,const std::atomic_bool* c,Log l):tools_(std::move(t)),cancel_(c),log_(std::move(l)){if(!log_)log_=[](auto&){};}
void Engine::check()const{if(cancel_&&cancel_->load())throw Cancelled();}
ProcessResult Engine::run(const fs::path& exe,Args args,int timeout,LineHandler line){
    check();args.insert(args.begin(),utf8(exe));
    auto r=runProcess(args,cancel_,std::move(line),std::chrono::milliseconds(static_cast<int64_t>(timeout)*1000));
    if(r.cancelled)throw Cancelled();
    check();return r;
}
Media parseProbeMetadata(const std::string& output,const fs::path& path,uintmax_t size){
    Media m;m.path=path;m.size=size;
    std::map<int,std::map<std::string,std::string>> streams;
    std::istringstream ss(output);
    std::string line;
    constexpr std::string_view prefix="streams.stream.";
    int sectionStream=-1,nextSection=0;
    bool inFormat=false;
    auto integer=[](std::string_view value)->std::optional<int>{
        int n=-1;auto [end,error]=std::from_chars(value.data(),value.data()+value.size(),n);
        if(error!=std::errc{}||end!=value.data()+value.size()||n<0)return std::nullopt;
        return n;
    };
    while(std::getline(ss,line)){
        // Windows FFprobe binaries can write CRLF through the CRT. The old
        // regex matched the raw line before trimming, so a trailing CR
        // caused every stream field to be silently discarded.
        line=trim(std::move(line));
        if(line.starts_with("\xEF\xBB\xBF"))line=trim(line.substr(3));
        if(line.empty())continue;
        if(line=="[STREAM]"){sectionStream=nextSection++;inFormat=false;continue;}
        if(line=="[/STREAM]"){sectionStream=-1;continue;}
        if(line=="[FORMAT]"){inFormat=true;sectionStream=-1;continue;}
        if(line=="[/FORMAT]"){inFormat=false;continue;}
        auto eq=line.find('=');
        if(eq==std::string::npos)continue;
        auto key=trim(line.substr(0,eq));auto value=unquote(line.substr(eq+1));
        if(key.starts_with(prefix)){
            auto dot=key.find('.',prefix.size());
            if(dot==std::string::npos)continue;
            auto ordinal=integer(std::string_view(key).substr(prefix.size(),dot-prefix.size()));
            if(ordinal&&dot+1<key.size())streams[*ordinal][key.substr(dot+1)]=std::move(value);
        }else if(key=="format.duration"||(inFormat&&key=="duration")){
            m.duration=std::max(m.duration,number(value));
        }else if(sectionStream>=0){
            if(key=="DISPOSITION:attached_pic"||key=="attached_pic")key="disposition.attached_pic";
            else if(key=="rotation")key="side_data.rotation";
            streams[sectionStream][key]=std::move(value);
        }
    }
    for(auto& [ordinal,s]:streams){
        (void)ordinal;
        const auto kind=s["codec_type"];
        m.duration=std::max(m.duration,number(s["duration"]));
        auto index=integer(s["index"]);
        // Never default an absent or invalid index to stream zero.
        if(!index)continue;
        if(kind=="video"&&s["disposition.attached_pic"]!="1"&&!m.video()){
            m.videoIndex=*index;m.width=static_cast<int>(number(s["width"]));m.height=static_cast<int>(number(s["height"]));
            m.videoCodec=s["codec_name"];m.pixelFormat=s["pix_fmt"];m.colorTransfer=s["color_transfer"];
            m.fps=fraction(s["avg_frame_rate"]);if(m.fps<=0)m.fps=fraction(s["r_frame_rate"]);
            for(auto&[key,value]:s)if(key.ends_with(".rotation")&&static_cast<int>(number(value))%180){std::swap(m.width,m.height);break;}
        }
        if(kind=="audio"){m.audioTracks++;if(!m.audio()){m.audioIndex=*index;m.audioCodec=s["codec_name"];}}
        if(kind=="subtitle")m.subtitleTracks++;
    }
    return m;
}
Media Engine::probe(const fs::path& p,ProgressFn cb){
    auto path=fs::absolute(p);
    auto size=fs::file_size(path);
    constexpr auto entries="stream=index,codec_name,codec_type,width,height,pix_fmt,avg_frame_rate,r_frame_rate,duration,color_transfer:stream_disposition=attached_pic:stream_side_data=rotation:format=duration";
    auto primary=run(tools_.ffprobe,{"-v","error","-show_entries",entries,"-of","flat",utf8(path)},60);
    auto recover=[&](Media& m){
        if(m.duration>0||lower(utf8(path.extension()))!=".webm")return;
        log_("Missing duration: scanning packet timestamps");
        double first=std::numeric_limits<double>::infinity(),last=-first;
        double videoFirst=first,videoLast=last;uint64_t videoPackets=0;
        auto started=std::chrono::steady_clock::now();double lastUpdate=-1;
        if(cb)cb({-1,0,-1,0,"Scanning WebM timestamps"});
        auto r=run(tools_.ffprobe,{"-v","error","-show_packets","-show_entries","packet=stream_index,pts_time,dts_time,duration_time","-of","compact=p=0:nk=0",utf8(path)},0,[&](const std::string& line){
            std::istringstream ss(line);std::string f;int idx=-1;double pts=NAN,dts=NAN,dur=0;
            while(std::getline(ss,f,'|')){auto eq=f.find('=');if(eq==f.npos)continue;auto k=f.substr(0,eq),v=trim(f.substr(eq+1));try{if(k=="stream_index")idx=std::stoi(v);else if(k=="pts_time")pts=std::stod(v);else if(k=="dts_time")dts=std::stod(v);else if(k=="duration_time")dur=std::stod(v);}catch(...){} }
            if(idx<0||(idx!=m.videoIndex&&idx!=m.audioIndex))return;
            double t=std::isfinite(pts)?pts:dts;if(!std::isfinite(t))return;
            first=std::min(first,t);last=std::max(last,t+(dur>0&&std::isfinite(dur)?dur:(idx==m.videoIndex&&m.fps>0?1/m.fps:0)));
            if(idx==m.videoIndex){videoFirst=std::min(videoFirst,t);videoLast=std::max(videoLast,t);++videoPackets;}
            if(cb){
                double elapsed=std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count();
                if(elapsed-lastUpdate>=1){lastUpdate=elapsed;cb({-1,0,-1,elapsed,"Scanning WebM timestamps · "+timeText(last-first)+" inspected"});}
            }
        });
        if(r.code==0&&!r.timedOut&&std::isfinite(first)&&std::isfinite(last)&&last>first){
            m.duration=last-first;
            if(videoPackets>1&&videoLast>videoFirst)m.measuredFps=static_cast<double>(videoPackets-1)/(videoLast-videoFirst);
            log_("Recovered duration: "+timeText(m.duration)+(m.measuredFps>0?" | measured video FPS: "+decimal(m.measuredFps):""));
        }
    };
    auto report=[&](const Media& m){
        if(utf8(path.filename()).starts_with(".geo-"))return;
        log_("FFprobe OK: "+utf8(path.filename())+" | video: "+(m.video()?m.videoCodec+" "+std::to_string(m.width)+"x"+std::to_string(m.height):"none")+" | audio: "+(m.audio()?m.audioCodec:"none")+" | duration: "+(m.duration>0?timeText(m.duration):"unknown"));
    };
    if(primary.code==0&&!primary.timedOut){
        auto media=parseProbeMetadata(primary.output,path,size);
        if(media.video()||media.audio()){recover(media);report(media);return media;}
    }
    // Different FFprobe writers and sparse/damaged WebM metadata can require
    // a second pass. Use the independent default section writer and increase
    // the container probe budget only on this fallback path.
    log_("FFprobe initial metadata incomplete for "+utf8(path.filename())+"; retrying with section-based metadata and extended probing");
    auto fallback=run(tools_.ffprobe,{"-v","error","-probesize","50000000","-analyzeduration","30000000","-show_entries",entries,"-of","default=noprint_wrappers=0:nokey=0",utf8(path)},90);
    if(fallback.code==0&&!fallback.timedOut){
        auto media=parseProbeMetadata(fallback.output,path,size);
        if(media.video()||media.audio()){
            log_("FFprobe fallback recovered media streams: "+utf8(path.filename()));
            recover(media);report(media);return media;
        }
    }
    auto diagnostic=[](const ProcessResult& result){
        auto text=trim(result.output);
        if(result.timedOut)return std::string("timed out");
        if(text.empty())return std::string("exit ")+std::to_string(result.code)+", empty metadata";
        // Include a bounded preview to distinguish missing/corrupt media
        // from parser incompatibility without flooding the activity log.
        return std::string("exit ")+std::to_string(result.code)+": "+text.substr(0,1200)+(text.size()>1200?" …":"");
    };
    throw Error("FFprobe could not identify a video/audio stream after both probes. Source may be incomplete, unsupported or unreadable. Flat probe: "+diagnostic(primary)+" | Section probe: "+diagnostic(fallback));
}
const std::set<std::string>& Engine::encoders(){
    if(!encoders_){
        auto r=run(tools_.ffmpeg,{"-hide_banner","-encoders"});if(r.code!=0)throw Error(errorTail(r));
        encoders_.emplace();std::istringstream ss(r.output);std::string l;std::regex re(R"(^\s*[VAS][A-Z.]{5}\s+(\S+))");std::smatch m;
        while(std::getline(ss,l))if(std::regex_search(l,m,re))encoders_->insert(m[1]);
    }return *encoders_;
}
bool Engine::testHardware(const std::string& e){
    if(hardware_.contains(e))return hardware_.at(e);
    if(!encoders().contains(e)){log_(e+": absent from FFmpeg build");return hardware_[e]=false;}
    log_("Testing "+e+" with a real synthetic encode");
    auto r=run(tools_.ffmpeg,{"-hide_banner","-v","error","-f","lavfi","-i","color=c=black:s=320x240:r=30","-frames:v","8","-an","-pix_fmt","yuv420p","-c:v",e,"-f","null","-"},25);
    bool ok=r.code==0&&!r.timedOut;
    if(ok) log_(e+": usable");
    else{
        std::string reason;
        if(r.timedOut)reason="hardware initialization timed out";
        else if(r.output.find("nvcuda.dll")!=std::string::npos)reason="NVIDIA CUDA driver/runtime unavailable (nvcuda.dll)";
        else if(r.output.find("amfrt64.dll")!=std::string::npos)reason="AMD AMF driver/runtime unavailable (amfrt64.dll)";
        else if(r.output.find("Current codec type is unsupported")!=std::string::npos)reason="codec not supported by current Intel QSV runtime";
        else{auto detail=trim(r.output);auto end=detail.find_first_of("\r\n");reason=detail.empty()?"exit "+std::to_string(r.code):detail.substr(0,std::min<size_t>(end,240));}
        log_(e+": unavailable - "+reason+"; fallback permitted");
    }
    return hardware_[e]=ok;
}
std::map<std::string,bool> Engine::diagnostics(){
    auto r=run(tools_.ffmpeg,{"-version"});log_(r.output.substr(0,r.output.find('\n')));
    for(auto&[_,es]:gpu)for(auto&e:es)testHardware(e);
    return hardware_;
}
std::vector<std::string> Engine::candidates(const Settings&s){
    std::vector<std::string> result;
    auto preference=s.hardware=="NVIDIA"?"nvenc":s.hardware=="Intel"?"qsv":s.hardware=="AMD"?"amf":"";
    if(s.hardware!="CPU only")for(auto&e:gpu.at(s.codec))if((std::string(preference).empty()||e.ends_with(preference))&&testHardware(e))result.push_back(e);
    if(encoders().contains(cpu.at(s.codec)))result.push_back(cpu.at(s.codec));
    // Native FFmpeg builds sometimes ship libaom rather than SVT-AV1.
    if(s.codec=="AV1"&&encoders().contains("libaom-av1"))result.push_back("libaom-av1");
    if(result.empty())throw Error("No usable encoder for "+s.codec);
    return result;
}
Args Engine::videoArgs(const Media&m,const Settings&s,const std::string& e,int64_t rate,int audio,double forceFps){
    Args a={"-i",utf8(m.path),"-map","0:"+std::to_string(m.videoIndex)};
    if(!s.mute&&m.audio())add(a,{"-map","0:"+std::to_string(m.audioIndex)});else add(a,{"-an"});
    add(a,{"-map_metadata",s.metadata?"0":"-1","-map_chapters","-1"});
    if(s.mode=="Remux"){add(a,{"-c","copy"});}
    else{
        auto adapted=s;if(forceFps>0)adapted.fps=0;
        auto f=filters(m,adapted,e!="ffv1");
        if(forceFps>0){if(!f.empty())f+=",";f+="fps="+decimal(forceFps);}
        if(!f.empty())add(a,{"-vf",f});
        if(forceFps>0)add(a,{"-r",decimal(forceFps),"-fps_mode","cfr"});
        add(a,{"-c:v",e});
        auto q=std::to_string(s.quality);auto b=std::to_string(rate);auto fast=s.preset=="fast"||s.preset=="veryfast";
        if(e=="libx264"||e=="libx265"){
            add(a,{"-preset",s.preset,"-pix_fmt","yuv420p"});if(rate)add(a,{"-b:v",b});else add(a,{"-crf",q});
        }else if(e=="libsvtav1"){add(a,{"-preset",s.preset=="slow"?"5":fast?"9":"7","-pix_fmt","yuv420p"});if(rate)add(a,{"-b:v",b});else add(a,{"-crf",std::to_string(std::min(63,s.quality+5))});}
        else if(e=="libaom-av1"||e=="libvpx-vp9"){
            if(e=="libvpx-vp9")add(a,{"-deadline","good"});
            add(a,{"-cpu-used",s.preset=="slow"?"2":fast?"5":"4","-pix_fmt","yuv420p","-b:v",rate?b:"0","-crf",std::to_string(std::min(63,s.quality+7))});
        }else if(e=="mpeg4"){
            add(a,{"-pix_fmt","yuv420p"});if(rate)add(a,{"-b:v",b});else add(a,{"-q:v",std::to_string(std::clamp(s.quality/4,2,31))});
        }else if(e=="ffv1"){
            add(a,{"-level","3","-coder","1","-context","1","-slicecrc","1"});
            if(f.empty()&&!m.pixelFormat.empty())add(a,{"-pix_fmt",m.pixelFormat});
        }else if(e.ends_with("_nvenc")){
            add(a,{"-preset",fast?"p4":"p5","-rc","vbr","-pix_fmt","yuv420p"});
            if(rate)add(a,{"-b:v",b,"-maxrate",std::to_string(rate*3/2),"-bufsize",std::to_string(rate*2)});else add(a,{"-cq",q,"-b:v","0"});
        }else if(e.ends_with("_qsv")){
            add(a,{"-preset","medium","-pix_fmt","nv12"});if(rate)add(a,{"-b:v",b});else add(a,{"-global_quality",q});
        }else if(e.ends_with("_amf")){
            add(a,{"-pix_fmt","nv12"});
            if(rate)add(a,{"-rc","vbr_peak","-b:v",b,"-maxrate",std::to_string(rate*3/2)});
            else{auto aq=e=="av1_amf"?std::to_string(s.quality*4):q;add(a,{"-rc","cqp","-qp_i",aq,"-qp_p",aq});}
        }
        if(!s.mute&&m.audio()){
            auto ac=s.output=="WebM"?"libopus":e=="ffv1"?"flac":s.output=="AVI"?"libmp3lame":"aac";
            add(a,{"-c:a",ac});if(std::string(ac)!="flac")add(a,{"-b:a",std::to_string(audio?audio:s.audioKbps)+"k"});
        }
    }
    if(s.output=="MP4"||s.output=="MOV"){
        add(a,{"-movflags","+faststart"});if(s.codec=="H.265"&&s.mode!="Remux")add(a,{"-tag:v","hvc1"});
    }return a;
}
Args Engine::otherArgs(const Media&m,const Settings&s){
    Args a={"-i",utf8(m.path)};
    if(isAudio(s.output)){
        if(!m.audio())throw Error("Source has no audio stream");
        const std::map<std::string,std::string> ac={{"MP3","libmp3lame"},{"M4A (AAC)","aac"},{"FLAC","flac"},{"WAV","pcm_s24le"},{"OGG (Vorbis)","libvorbis"},{"Opus","libopus"}};
        add(a,{"-map","0:"+std::to_string(m.audioIndex),"-vn","-c:a",ac.at(s.output)});
        if(s.output=="FLAC")add(a,{"-compression_level","8"});else if(s.output!="WAV")add(a,{"-b:a",std::to_string(s.audioKbps)+"k"});
    }else{
        if(!m.video())throw Error("Source has no visual stream");
        auto f=filters(m,s,false);
        if(s.output=="GIF (animated)"){
            if(!s.fps){if(!f.empty())f+=",";f+="fps=15";}
            if(!f.empty())f+=",";
            add(a,{"-filter_complex","[0:"+std::to_string(m.videoIndex)+"]"+f+"split[a][b];[a]palettegen[p];[b][p]paletteuse[gif]","-map","[gif]","-an","-loop","0"});
        }else{
            const std::map<std::string,std::string> vc={{"JPEG","mjpeg"},{"PNG","png"},{"WebP","libwebp"},{"BMP","bmp"},{"TIFF","tiff"}};
            add(a,{"-map","0:"+std::to_string(m.videoIndex),"-an"});if(!f.empty())add(a,{"-vf",f});
            add(a,{"-frames:v","1","-c:v",vc.at(s.output)});
            if(s.output=="JPEG")add(a,{"-q:v",std::to_string(std::clamp(s.quality/4,2,31))});
            if(s.output=="PNG")add(a,{"-compression_level","9"});
            if(s.output=="WebP")add(a,{"-quality",std::to_string(std::clamp(120-s.quality*2,1,100)),"-compression_level","6"});
        }
    }
    add(a,{"-map_metadata",s.metadata?"0":"-1"});return a;
}
void Engine::encode(Args a,double duration,const std::string& stage,const ProgressFn& cb,double offset,double scale){
    Args args={"-hide_banner","-nostdin","-y","-v","warning","-nostats","-progress","pipe:1"};args.insert(args.end(),a.begin(),a.end());
    auto started=std::chrono::steady_clock::now();double sec=0,speed=0;
    auto r=run(tools_.ffmpeg,std::move(args),0,[&](const std::string& l){
        auto eq=l.find('=');if(eq==l.npos)return;auto k=l.substr(0,eq),v=trim(l.substr(eq+1));
        if(k=="out_time_us"||k=="out_time_ms")sec=number(v)/1e6;
        else if(k=="speed")speed=number(v);
        else if(k=="progress"&&cb){
            double pct=duration>0?std::clamp(100*sec/duration,0.,99.8):-1;
            cb({pct<0?-1:offset+pct*scale,speed,speed>0&&duration>0?std::max(0.,(duration-sec)/speed):-1,std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count(),stage});
        }
    });
    if(r.code!=0||r.timedOut)throw Error(errorTail(r));
    if(cb)cb({offset+100*scale,speed,0,std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count(),stage});
}
uintmax_t Engine::verify(const fs::path&p,const Media&original,const Settings&s){
    if(!fs::is_regular_file(p)||!fs::file_size(p))throw Error("Empty output");
    auto m=probe(p);
    if((isVideo(s.output)||!isAudio(s.output))&&!m.video())throw Error("Verification: output missing visual stream");
    if((isAudio(s.output)||(isVideo(s.output)&&original.audio()&&!s.mute))&&!m.audio())throw Error("Verification: output missing audio stream");
    if((isVideo(s.output)||isAudio(s.output))&&original.duration>3&&(!m.duration||std::abs(m.duration-original.duration)>std::max(2.,original.duration*.08)))throw Error("Verification: duration differs unexpectedly");
    return fs::file_size(p);
}
Result Engine::convert(const Media&m,const Settings&s,ProgressFn cb){
    validate(s);check();if(isVideo(s.output)&&!m.video())throw Error("Source has no video stream");
    auto fallback=[&](const std::string& reason){
        log_("Remux fallback: "+reason+"; quality encoding");auto next=s;next.mode="Quality";
        if(std::find(compat.at(s.output).begin(),compat.at(s.output).end(),next.codec)==compat.at(s.output).end())next.codec=compat.at(s.output).front();
        auto r=convert(m,next,cb);r.warnings.push_back("Remux unavailable; re-encoded: "+reason);return r;
    };
    if(s.mode=="Remux"&&(s.output=="MP4"||s.output=="MOV")&&m.videoCodec=="vp8")return fallback("VP8 incompatible with selected container");
    auto dest=destination(m,s);std::optional<uintmax_t> cap;int64_t rate=0;int audio=s.audioKbps;
    if(s.mode=="Target size"){
        if(m.duration<=0)throw Error("Target size requires known duration");
        double limit=std::numeric_limits<double>::infinity();
        if(s.reduction)limit=static_cast<double>(m.size)*(1-s.reduction/100);
        if(s.targetMiB)limit=std::min(limit,s.targetMiB*1048576);
        cap=static_cast<uintmax_t>(limit);
        double totalD=static_cast<double>(*cap)*8*.95/m.duration;
        if(!std::isfinite(totalD)||totalD>1e12)throw Error("Invalid target bitrate");
        auto total=static_cast<int64_t>(totalD);
        audio=m.audio()&&!s.mute?std::min(audio,static_cast<int>(std::clamp<int64_t>(total/5000,24,512))):0;
        rate=total-audio*1000;
        if(rate<15000)throw Error("Target too small for the media duration; relax limit or mute audio");
        log_("Target "+bytes(*cap)+" | video "+std::to_string(rate/1000)+" kbps | audio "+std::to_string(audio)+" kbps");
    }
    auto es=isVideo(s.output)&&s.mode!="Remux"?candidates(s):std::vector<std::string>{s.mode=="Remux"?"copy":"FFmpeg"};
    TempSet temps;fs::path best;uintmax_t bestSize=std::numeric_limits<uintmax_t>::max();std::string bestEncoder,lastError;double bestFps=0;
    Result result;result.cap=cap;
    if(isVideo(s.output)){
        if(m.audioTracks>1&&!s.mute)result.warnings.push_back("Only first audio track included");
        if(m.subtitleTracks)result.warnings.push_back("Subtitles are not included");
        if(s.mode!="Remux"&&s.codec!="FFV1 (lossless)"&&(m.pixelFormat.find("10le")!=std::string::npos||m.pixelFormat.find("12le")!=std::string::npos||m.pixelFormat.find("16le")!=std::string::npos||m.pixelFormat.find("p010")!=std::string::npos||m.colorTransfer=="smpte2084"||m.colorTransfer=="arib-std-b67"))result.warnings.push_back("HDR/high-bit-depth input is encoded to standard 8-bit; automatic tone mapping unavailable");
    }else if(!isAudio(s.output)&&s.output!="GIF (animated)"&&m.duration>1)result.warnings.push_back("Still image exports first frame only");
    for(auto& e:es){
        int64_t local=rate;double forceFps=0;
        for(int i=0;i<(cap?s.attempts:1);++i){
            check();++result.attempts;
            auto tmp=temps.add(dest.parent_path()/path8(".geo-"+uniqueId()+utf8(dest.extension())));
            log_("Attempt "+std::to_string(result.attempts)+": "+e+" | "+utf8(m.path.filename())+(local?" | "+std::to_string(local/1000)+" kbps":""));
            try{
                auto a=isVideo(s.output)?videoArgs(m,s,e,local,audio,forceFps):otherArgs(m,s);
                if(cap&&s.twoPass&&(e=="libx264"||e=="libvpx-vp9"||e=="libaom-av1")){
                    auto pd=temps.add(dest.parent_path()/path8(".geo-pass-"+uniqueId()));fs::create_directory(pd);
                    auto passlog=utf8(pd/"stats");auto firstSettings=s;firstSettings.mute=true;
                    auto first=videoArgs(m,firstSettings,e,local,0);
                    for(auto op:{"-movflags","-tag:v"}){auto it=std::find(first.begin(),first.end(),op);if(it!=first.end())first.erase(it,it+2);}
#ifdef _WIN32
                    add(first,{"-pass","1","-passlogfile",passlog,"-f","null","NUL"});
#else
                    add(first,{"-pass","1","-passlogfile",passlog,"-f","null","/dev/null"});
#endif
                    encode(std::move(first),m.duration,e+" | pass 1/2",cb,0,.5);
                    add(a,{"-pass","2","-passlogfile",passlog,utf8(tmp)});
                    encode(std::move(a),m.duration,e+" | pass 2/2",cb,50,.5);
                }else{a.push_back(utf8(tmp));encode(std::move(a),m.duration,e,cb);}
                auto size=verify(tmp,m,s);
                if(size<bestSize){if(!best.empty()){std::error_code ec;fs::remove(best,ec);}best=tmp;bestSize=size;bestEncoder=e;bestFps=forceFps;}
                if(!cap||size<=*cap)break;
                log_("Verified "+bytes(size)+" exceeds cap; adjusting bitrate");
                local=std::max<int64_t>(15000,static_cast<int64_t>(local*(static_cast<double>(*cap)/size)*.90));
            }catch(const Cancelled&){throw;}catch(const std::exception& ex){
                lastError=ex.what();log_(e+" failed: "+lastError);
                auto error=lower(lastError);
                const bool rateRejected=(error.find("frame rate")!=std::string::npos||error.find("framerate")!=std::string::npos)&&error.find("unsupported")!=std::string::npos;
                if(e.ends_with("_qsv")&&forceFps==0&&rateRejected){
                    forceFps=qsvRetryFps(m,s);
                    if(forceFps>0){
                        log_("QSV frame-rate recovery: retrying "+e+" at "+decimal(forceFps)+" FPS (CFR) before CPU fallback");
                        --i;continue; // Compatibility retry does not consume size-retry budget.
                    }
                }
                break;
            }
        }
        if(!best.empty()&&(!cap||bestSize<=*cap))break;
    }
    if(best.empty()&&s.mode=="Remux"){check();auto r=fallback(lastError);r.attempts+=result.attempts;return r;}
    if(best.empty())throw Error(lastError.empty()?"All encoders failed":lastError);
    if(cap&&bestSize>*cap){if(s.strict)throw Error("Strict size: smallest verified output "+bytes(bestSize)+" exceeds "+bytes(*cap)+"; nothing saved");result.warnings.push_back("Size cap not reached");}
    if(bestSize>=m.size)result.warnings.push_back("Output is not smaller than source");
    if(bestFps>0)result.warnings.push_back("QSV compatibility: normalized to "+decimal(bestFps)+" FPS (CFR); frames may be duplicated or dropped");
    check();
    // Pick a fresh collision-free name and publish atomically without replacing an existing file.
    {static std::mutex publishMutex;std::lock_guard lock(publishMutex);
        if(fs::exists(dest))dest=destination(m,s);
        check();publish(best,dest);}
    result.output=dest;result.size=bestSize;result.encoder=bestEncoder;
    if(cb)cb({100,0,0,0,"Verified"});
    return result;
}
}
