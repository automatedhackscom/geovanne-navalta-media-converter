#pragma once
#include "process.hpp"
#include <map>
#include <set>
#include <stdexcept>
#include <optional>
#include <cstdint>
namespace geo {
struct Error:std::runtime_error{using runtime_error::runtime_error;};
struct Cancelled:Error{Cancelled():Error("Cancelled"){}};
struct Tools{fs::path ffmpeg,ffprobe;};
Tools findTools(const fs::path& custom={},const fs::path& application={});
struct Media {
    fs::path path; uintmax_t size=0; double duration=0,fps=0,measuredFps=0;
    int width=0,height=0,videoIndex=-1,audioIndex=-1,audioTracks=0,subtitleTracks=0;
    std::string videoCodec,audioCodec,pixelFormat,colorTransfer;
    bool video()const{return videoIndex>=0;} bool audio()const{return audioIndex>=0;}
};
// Parses FFprobe flat or default output, including Windows CRLF and UTF-8 BOM.
Media parseProbeMetadata(const std::string& output, const fs::path& path={}, uintmax_t size=0);
struct Settings {
    std::string output="MP4",codec="H.264",mode="Quality",hardware="Auto GPU",preset="medium";
    int quality=20,height=0,audioKbps=192,attempts=3;
    double fps=0,reduction=30,targetMiB=0;
    bool strict=true,twoPass=true,mute=false,metadata=true,sameFolder=false;
    fs::path outputFolder;
};
struct Progress {double percent=0,speed=0,eta=-1,elapsed=0;std::string stage;};
struct Result {fs::path output;uintmax_t size=0;std::string encoder;int attempts=0;std::optional<uintmax_t> cap;std::vector<std::string> warnings;};
using Log=std::function<void(const std::string&)>;
using ProgressFn=std::function<void(const Progress&)>;
std::string bytes(uintmax_t n);
std::string timeText(double seconds);
const std::map<std::string,std::string>& formats();
const std::map<std::string,std::vector<std::string>>& compatibility();
bool isVideo(const std::string& f);
bool isAudio(const std::string& f);
bool supportedInput(const fs::path& p);
void validate(const Settings& s);
class Engine {
    Tools tools_; const std::atomic_bool* cancel_; Log log_;
    std::optional<std::set<std::string>> encoders_;std::map<std::string,bool> hardware_;
    void check()const;
    ProcessResult run(const fs::path& exe,Args args,int timeout=30,LineHandler line={});
    bool testHardware(const std::string& encoder);
    std::vector<std::string> candidates(const Settings& s);
    Args videoArgs(const Media&,const Settings&,const std::string&,int64_t rate,int audio,double forceFps=0);
    Args otherArgs(const Media&,const Settings&);
    void encode(Args args,double duration,const std::string& stage,const ProgressFn& cb,double offset=0,double scale=1);
    uintmax_t verify(const fs::path&,const Media&,const Settings&);
public:
    Engine(Tools t,const std::atomic_bool* cancel=nullptr,Log logger={});
    Media probe(const fs::path&,ProgressFn cb={});
    const std::set<std::string>& encoders();
    std::map<std::string,bool> diagnostics();
    Result convert(const Media&,const Settings&,ProgressFn cb={});
};
}
