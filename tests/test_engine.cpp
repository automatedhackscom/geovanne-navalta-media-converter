#include "engine.hpp"
#include "zip.hpp"
#include <iostream>
#include <fstream>
#include <thread>
#include <atomic>
#include <random>
#include <algorithm>
#include <cstdlib>
using namespace geo;
void require(bool v,const std::string&m){if(!v)throw std::runtime_error(m);}
int main(int argc,char**argv){
    // This test executable can act as a deterministic FFprobe child to test
    // fallback behavior through the real process runner, on Windows or Linux.
    if(argc>1&&std::string(argv[1])=="-v"){
        bool sections=false,empty=false;
        for(int i=1;i<argc;++i){
            std::string a=argv[i];
            if(a.starts_with("default="))sections=true;
            if(a.find("emptyprobe")!=std::string::npos)empty=true;
        }
        if(sections&&!empty){
            std::cout<<"[STREAM]\r\nindex=2\r\ncodec_type=video\r\ncodec_name=vp9\r\nwidth=320\r\nheight=240\r\navg_frame_rate=24/1\r\nDISPOSITION:attached_pic=0\r\n[/STREAM]\r\n[FORMAT]\r\nduration=3.0\r\n[/FORMAT]\r\n";
        }else std::cout<<"format.duration=3.0\r\n";
        return 0;
    }
    // Simulates the exact QSV frame-rate rejection from the reported log.
    // Successful mock GPU encodes are performed by the actual CPU encoder;
    // these tests do not claim to exercise Intel physical hardware.
    if(argc>1&&std::string(argv[1])=="-hide_banner"){
        const char* real=std::getenv("GEO_TEST_REAL_FFMPEG");
        if(!real)return 2;
        Args args(argv+1,argv+argc);
        auto has=[&](const std::string& arg){return std::find(args.begin(),args.end(),arg)!=args.end();};
        if(has("-encoders")){std::cout<<" V..... h264_qsv Mock QSV\n V..... libx264 CPU H264\n";return 0;}
        if(has("h264_qsv")){
            if(!has("-progress"))return 0; // synthetic hardware test passes
            if(!has("cfr")||!has("-r")||std::getenv("GEO_TEST_REJECT_CFR")){
                std::cerr<<"[h264_qsv] Current frame rate is unsupported\n";return 1;
            }
            auto vf=std::find(args.begin(),args.end(),"-vf");
            if(vf==args.end()||std::next(vf)==args.end()||std::next(vf)->find("fps=")==std::string::npos){std::cerr<<"Missing explicit normalization filter\n";return 1;}
            for(auto& a:args){if(a=="h264_qsv")a="libx264";else if(a=="-global_quality")a="-crf";else if(a=="nv12")a="yuv420p";}
        }
        args.insert(args.begin(),real);
        auto r=runProcess(args);std::cout<<r.output;return r.code;
    }
    int passed=0,failed=0;
    auto test=[&](const std::string&name,auto fn){try{fn();std::cout<<"PASS "<<name<<std::endl;++passed;}catch(const std::exception&e){std::cerr<<"FAIL "<<name<<": "<<e.what()<<std::endl;++failed;}};
    auto root=fs::temp_directory_path()/path8("geo-test-"+std::to_string(std::random_device{}()));fs::create_directories(root);
    struct Clean{fs::path p;~Clean(){std::error_code ec;fs::remove_all(p,ec);}} cleanup{root};
    try{
        Tools t=findTools(argc>1?path8(argv[1]):fs::path{},fs::absolute(argv[0]).parent_path());
        auto source=root/path8("sample input - é.webm");
        auto p=runProcess({utf8(t.ffmpeg),"-hide_banner","-loglevel","error","-y","-f","lavfi","-i","testsrc2=size=320x240:rate=24","-f","lavfi","-i","sine=frequency=440:sample_rate=48000","-t","3","-c:v","libvpx-vp9","-b:v","900k","-c:a","libopus","-b:a","96k",utf8(source)});
        require(p.code==0,"Sample creation: "+p.output);
        std::atomic_bool cancel=false;Engine engine(t,&cancel);
        auto m=engine.probe(source);Settings base;base.outputFolder=root/"output";base.hardware="CPU only";
        std::vector<fs::path> files;
        auto convert=[&](Settings s){auto r=engine.convert(m,s);require(fs::exists(r.output),"missing output");files.push_back(r.output);return r;};
        test("Windows CRLF + BOM metadata regression",[&]{
            auto sample=std::string("\xEF\xBB\xBF")+"streams.stream.0.index=0\r\nstreams.stream.0.codec_type=\"video\"\r\nstreams.stream.0.codec_name=\"vp9\"\r\nstreams.stream.0.width=320\r\nstreams.stream.0.height=240\r\nstreams.stream.0.avg_frame_rate=24/1\r\nstreams.stream.0.disposition.attached_pic=0\r\nstreams.stream.1.index=1\r\nstreams.stream.1.codec_type=\"audio\"\r\nstreams.stream.1.codec_name=\"opus\"\r\nformat.duration=\"3.001\"\r\n";
            auto v=parseProbeMetadata(sample,source,m.size);
            require(v.videoIndex==0&&v.audioIndex==1&&v.videoCodec=="vp9"&&v.audioCodec=="opus"&&v.width==320&&v.height==240&&v.fps==24&&v.duration>3,"CRLF probe parse");
        });
        test("Real FFprobe flat output converted to Windows CRLF",[&]{
            auto raw=runProcess({utf8(t.ffprobe),"-v","error","-show_entries","stream=index,codec_name,codec_type,width,height,avg_frame_rate:stream_disposition=attached_pic:format=duration","-of","flat",utf8(source)});
            require(raw.code==0,"FFprobe raw output");
            std::string crlf;for(char c:raw.output){if(c=='\r')continue;if(c=='\n')crlf+="\r";crlf+=c;}
            auto v=parseProbeMetadata(crlf,source,m.size);
            require(v.videoIndex==m.videoIndex&&v.audioIndex==m.audioIndex&&v.videoCodec==m.videoCodec&&v.audioCodec==m.audioCodec&&v.duration==m.duration,"CRLF real output");
        });
        test("Real FFprobe default section output",[&]{
            auto raw=runProcess({utf8(t.ffprobe),"-v","error","-probesize","50000000","-analyzeduration","30000000","-show_entries","stream=index,codec_name,codec_type,width,height,avg_frame_rate:stream_disposition=attached_pic:format=duration","-of","default=noprint_wrappers=0:nokey=0",utf8(source)});
            require(raw.code==0,"FFprobe section writer");
            auto v=parseProbeMetadata(raw.output,source,m.size);
            require(v.videoIndex==m.videoIndex&&v.audioIndex==m.audioIndex&&v.videoCodec==m.videoCodec&&v.audioCodec==m.audioCodec&&v.duration==m.duration,"section output");
        });
        test("Missing index rejected; cover art skipped",[&]{
            auto v=parseProbeMetadata("streams.stream.0.codec_type=\"video\"\r\nstreams.stream.1.index=4\r\nstreams.stream.1.codec_type=\"video\"\r\nstreams.stream.1.disposition.attached_pic=1\r\nstreams.stream.2.index=7\r\nstreams.stream.2.codec_type=\"audio\"\r\n");
            require(!v.video()&&v.audioIndex==7,"missing index/cover art"); 
        });
        test("FFprobe automatic second writer fallback via subprocess",[&]{
            std::string logs;Engine fake({t.ffmpeg,fs::absolute(argv[0])},nullptr,[&](auto& l){logs+=l+"\n";});
            auto v=fake.probe(source);
            require(v.videoIndex==2&&v.videoCodec=="vp9"&&v.duration==3&&logs.find("fallback recovered")!=std::string::npos,"fallback failed");
        });
        test("FFprobe empty metadata produces useful diagnostics",[&]{
            auto empty=root/"emptyprobe.webm";std::ofstream(empty).put('x');
            Engine fake({t.ffmpeg,fs::absolute(argv[0])});bool caught=false;
            try{fake.probe(empty);}catch(const Error& err){std::string message=err.what();caught=message.find("Flat probe:")!=std::string::npos&&message.find("Section probe:")!=std::string::npos;}
            require(caught,"missing explicit diagnostics");
        });
        test("probe Unicode path",[&]{require(m.width==320&&m.height==240&&m.audio()&&m.video()&&m.duration>2.9,"metadata");});
        test("MP4 H.264 and collision safety",[&]{auto x=convert(base);auto y=convert(base);require(x.output!=y.output,"overwrite");require(engine.probe(x.output).videoCodec=="h264","codec");});
        test("resize FPS and mute",[&]{auto s=base;s.height=120;s.fps=12;s.mute=true;auto r=convert(s);auto v=engine.probe(r.output);require(v.height==120&&!v.audio()&&std::abs(v.fps-12)<.1,"resize or mute");});
        test("audio extraction MP3",[&]{auto s=base;s.output="MP3";require(engine.probe(convert(s).output).audioCodec=="mp3","audio codec");});
        test("FLAC",[&]{auto s=base;s.output="FLAC";require(engine.probe(convert(s).output).audioCodec=="flac","audio codec");});
        test("PNG first frame",[&]{auto s=base;s.output="PNG";require(engine.probe(convert(s).output).videoCodec=="png","PNG");});
        test("WebP",[&]{auto s=base;s.output="WebP";require(engine.probe(convert(s).output).videoCodec=="webp","WebP");});
        test("animated GIF",[&]{auto s=base;s.output="GIF (animated)";s.fps=8;s.height=100;require(engine.probe(convert(s).output).videoCodec=="gif","GIF");});
        test("remux MKV",[&]{auto s=base;s.output="MKV";s.mode="Remux";require(engine.probe(convert(s).output).videoCodec=="vp9","remux re-encoded");});
        test("Live VP8 Opus WebM duration and MP4 fallback",[&]{
            auto live=root/"live.webm";auto gen=runProcess({utf8(t.ffmpeg),"-v","error","-y","-f","lavfi","-i","testsrc2=size=320x240:rate=24","-f","lavfi","-i","sine=frequency=440","-t","3","-c:v","libvpx","-c:a","libopus","-f","webm","-live","1",utf8(live)});
            require(gen.code==0,gen.output);bool scanning=false;auto v=engine.probe(live,[&](const Progress&p){if(p.percent<0&&p.stage.find("Scanning")!=std::string::npos)scanning=true;});require(v.videoCodec=="vp8"&&v.duration>2.9&&v.duration<3.2&&scanning&&std::abs(v.measuredFps-24)<.2,"duration recovery and live analysis");auto s=base;s.mode="Remux";auto r=engine.convert(v,s);auto out=engine.probe(r.output);require(out.videoCodec=="h264"&&out.audioCodec=="aac"&&!r.warnings.empty(),"fallback codecs");s.mode="Target size";s.targetMiB=.15;s.reduction=0;require(engine.convert(v,s).size<=.15*1048576,"target");
        });
        test("QSV frame-rate error retry, verified CFR and source FPS ceiling",[&]{
            auto env=[](const char* name,const std::string& value){
#ifdef _WIN32
                _putenv_s(name,value.c_str());
#else
                if(value.empty())unsetenv(name);else setenv(name,value.c_str(),1);
#endif
            };
            env("GEO_TEST_REAL_FFMPEG",utf8(t.ffmpeg));
            struct Reset{decltype(env)& set;~Reset(){set("GEO_TEST_REAL_FFMPEG","");set("GEO_TEST_REJECT_CFR","");}} reset{env};
            std::string logs;Engine fake({fs::absolute(argv[0]),t.ffprobe},nullptr,[&](auto& l){logs+=l+"\n";});
            auto s=base;s.hardware="Intel";s.fps=15;
            auto bad=m;bad.fps=1000;bad.measuredFps=24;
            auto r=fake.convert(bad,s);
            auto out=engine.probe(r.output);
            require(r.encoder=="h264_qsv"&&r.attempts==2&&std::abs(out.fps-15)<.1,"QSV normalized retry failed");
            require(logs.find("QSV frame-rate recovery")!=logs.npos&&!r.warnings.empty(),"missing CFR warning");
            env("GEO_TEST_REJECT_CFR","1");
            auto cpu=fake.convert(bad,s);
            require(cpu.encoder=="libx264"&&cpu.attempts==3,"bounded GPU retries and CPU fallback");
            require(engine.probe(cpu.output).audio(),"CPU fallback audio");
        });
        test("strict target + two pass",[&]{auto s=base;s.mode="Target size";s.reduction=0;s.targetMiB=.12;auto r=convert(s);require(r.size<=static_cast<uintmax_t>(.12*1048576),"cap");});
        test("impossible strict target",[&]{auto s=base;s.mode="Target size";s.reduction=99.9;bool caught=false;try{engine.convert(m,s);}catch(const Error&){caught=true;}require(caught,"target unexpectedly accepted");});
        test("FFV1 MKV",[&]{auto s=base;s.output="MKV";s.codec="FFV1 (lossless)";auto v=engine.probe(convert(s).output);require(v.videoCodec=="ffv1"&&v.audioCodec=="flac","lossless codecs");});
        test("VP9 WebM",[&]{auto s=base;s.output="WebM";s.codec="VP9";require(engine.probe(convert(s).output).videoCodec=="vp9","VP9");});
        test("H.265",[&]{if(!engine.encoders().contains("libx265"))throw Error("libx265 unavailable in test FFmpeg");auto s=base;s.codec="H.265";s.preset="fast";require(engine.probe(convert(s).output).videoCodec=="hevc","HEVC");});
        test("AVI MPEG-4",[&]{auto s=base;s.output="AVI";s.codec="MPEG-4";require(engine.probe(convert(s).output).videoCodec=="mpeg4","AVI");});
        test("MOV H.264",[&]{auto s=base;s.output="MOV";require(engine.probe(convert(s).output).videoCodec=="h264","MOV");});
        test("AAC M4A",[&]{auto s=base;s.output="M4A (AAC)";require(engine.probe(convert(s).output).audioCodec=="aac","AAC");});
        test("WAV PCM",[&]{auto s=base;s.output="WAV";require(engine.probe(convert(s).output).audioCodec=="pcm_s24le","PCM");});
        test("JPEG BMP TIFF",[&]{for(auto& f:std::vector<std::pair<std::string,std::string>>{{"JPEG","mjpeg"},{"BMP","bmp"},{"TIFF","tiff"}}){auto s=base;s.output=f.first;require(engine.probe(convert(s).output).videoCodec==f.second,f.first);}});
        test("Opus",[&]{auto s=base;s.output="Opus";require(engine.probe(convert(s).output).audioCodec=="opus","Opus");});
        test("AV1",[&]{auto s=base;s.codec="AV1";s.preset="fast";require(engine.probe(convert(s).output).videoCodec=="av1","AV1");});
        test("OGG Vorbis",[&]{auto s=base;s.output="OGG (Vorbis)";s.audioKbps=96;require(engine.probe(convert(s).output).audioCodec=="vorbis","Vorbis");});
        test("auto GPU fallback",[&]{auto s=base;s.hardware="Auto GPU";convert(s);});
        test("parallel same stem collision",[&]{
            Result a,b;std::exception_ptr ex1,ex2;
            std::thread x([&]{try{Engine e(t);a=e.convert(m,base);}catch(...){ex1=std::current_exception();}});
            std::thread y([&]{try{Engine e(t);b=e.convert(m,base);}catch(...){ex2=std::current_exception();}});
            x.join();y.join();if(ex1)std::rethrow_exception(ex1);if(ex2)std::rethrow_exception(ex2);
            require(a.output!=b.output&&fs::exists(a.output)&&fs::exists(b.output),"colliding output");files.push_back(a.output);files.push_back(b.output);
        });
        test("cancel running process",[&]{cancel=false;std::thread worker([&]{std::this_thread::sleep_for(std::chrono::milliseconds(300));cancel=true;});
            auto r=runProcess({utf8(t.ffmpeg),"-re","-f","lavfi","-i","testsrc2=size=128x96:rate=24","-t","10","-f","null","-"},&cancel);worker.join();cancel=false;require(r.cancelled,"not cancelled");});
        test("ZIP64 export",[&]{auto archive=root/"result.zip";exportZip(archive,files);std::ifstream in(archive,std::ios::binary);char magic[4];in.read(magic,4);require(in&&magic[0]=='P'&&magic[1]=='K',"archive signature");if(argc>2)fs::copy_file(archive,path8(argv[2]),fs::copy_options::overwrite_existing);});
        test("source and temp files protected",[&]{require(fs::file_size(source)==m.size,"source changed");for(auto&p:fs::directory_iterator(base.outputFolder))require(!utf8(p.path().filename()).starts_with(".geo-"),"temporary file left");});
    }catch(const std::exception& e){std::cerr<<"FATAL "<<e.what()<<std::endl;return 1;}
    std::cout<<passed<<" passed, "<<failed<<" failed\n";return failed?1:0;
}
