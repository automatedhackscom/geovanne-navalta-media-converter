#include "process.hpp"
#include <algorithm>
#include <array>
#include <cerrno>
#include <stdexcept>
#include <thread>
#include <mutex>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#else
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#endif
namespace geo {
std::string utf8(const fs::path& p) {
    auto s=p.u8string(); return {reinterpret_cast<const char*>(s.data()),s.size()};
}
fs::path path8(const std::string& s) { return fs::path(std::u8string(reinterpret_cast<const char8_t*>(s.data()),s.size())); }
namespace {
struct Collector {
    ProcessResult result;
    LineHandler callback;
    std::string pending;
    void add(const char* data,size_t n){
        result.output.append(data,n);
        if(result.output.size()>4*1024*1024) result.output.erase(0,result.output.size()-2*1024*1024);
        if(!callback)return;
        pending.append(data,n);
        size_t pos=0;
        while(true){
            auto e=pending.find('\n',pos);if(e==std::string::npos)break;
            auto l=pending.substr(pos,e-pos); if(!l.empty()&&l.back()=='\r')l.pop_back();
            try{callback(l);}catch(...){} pos=e+1;
        }
        if(pos)pending.erase(0,pos);
        if(pending.size()>128*1024)pending.clear();
    }
    void finish(){if(callback&&!pending.empty()){try{callback(pending);}catch(...){}}}
};
#ifdef _WIN32
std::wstring widen(const std::string& s){
    if(s.empty())return {};
    int size=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),nullptr,0);
    if(!size)throw std::runtime_error("Invalid UTF-8 process argument");
    std::wstring w(size,L'\0');MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),w.data(),size);return w;
}
// Microsoft C runtime argument quoting, including trailing backslashes and embedded quotes.
std::wstring quote(const std::wstring& s){
    std::wstring q=L"\"";size_t slash=0;
    for(wchar_t c:s){
        if(c==L'\\'){++slash;continue;}
        if(c==L'"'){q.append(slash*2+1,L'\\');q+=L'"';slash=0;}
        else{q.append(slash,L'\\');slash=0;q+=c;}
    }
    q.append(slash*2,L'\\');q+=L'"';return q;
}
struct Handle{HANDLE p=nullptr;~Handle(){if(p&&p!=INVALID_HANDLE_VALUE)CloseHandle(p);}
    Handle()=default;Handle(const Handle&)=delete;Handle& operator=(const Handle&)=delete;
    void close(){if(p&&p!=INVALID_HANDLE_VALUE)CloseHandle(p);p=nullptr;}
};
#endif
}
ProcessResult runProcess(const Args& args,const std::atomic_bool* cancel,LineHandler line,std::chrono::milliseconds timeout){
    Collector c; c.callback=std::move(line); if(args.empty()){c.result.output="Empty process command";return c.result;}
    if(cancel&&cancel->load()){c.result.cancelled=true;return c.result;}
    auto began=std::chrono::steady_clock::now();
    auto stop=[&]{
        if(cancel&&cancel->load()){c.result.cancelled=true;return true;}
        if(timeout.count()>0&&std::chrono::steady_clock::now()-began>=timeout){c.result.timedOut=true;return true;}
        return false;
    };
    std::array<char,32768> buf{};
#ifdef _WIN32
    static std::mutex launchMutex;
    Handle rd,wr,input,process,thread;
    PROCESS_INFORMATION pi{};
    {
        std::lock_guard lock(launchMutex);
        SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
        if(!CreatePipe(&rd.p,&wr.p,&sa,0)||!SetHandleInformation(rd.p,HANDLE_FLAG_INHERIT,0)){
            c.result.output="Unable to create FFmpeg pipe";return c.result;
        }
        input.p=CreateFileW(L"NUL",GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,&sa,OPEN_EXISTING,0,nullptr);
        STARTUPINFOW si{};si.cb=sizeof(si);si.dwFlags=STARTF_USESTDHANDLES;si.hStdInput=input.p;si.hStdOutput=wr.p;si.hStdError=wr.p;
        std::wstring cmd;for(const auto& a:args){if(!cmd.empty())cmd+=L' ';cmd+=quote(widen(a));}
        auto executable=widen(args[0]);
        if(!CreateProcessW(executable.c_str(),cmd.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&pi)){
            c.result.output="CreateProcess failed: Windows error "+std::to_string(GetLastError());return c.result;
        }
        process.p=pi.hProcess;thread.p=pi.hThread;wr.close();input.close();
    }
    bool terminated=false;
    for(;;){
        DWORD available=0;
        while(PeekNamedPipe(rd.p,nullptr,0,nullptr,&available,nullptr)&&available){
            DWORD n=0;if(!ReadFile(rd.p,buf.data(),std::min<DWORD>(available,static_cast<DWORD>(buf.size())),&n,nullptr)||!n)break;
            c.add(buf.data(),n);
            if(stop()&&!terminated){TerminateProcess(process.p,1);terminated=true;}
        }
        if(WaitForSingleObject(process.p,0)==WAIT_OBJECT_0){
            DWORD leftover=0;if(!PeekNamedPipe(rd.p,nullptr,0,nullptr,&leftover,nullptr)||!leftover)break;
        }
        if(stop()&&!terminated){TerminateProcess(process.p,1);terminated=true;}
        std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }
    DWORD code=1;GetExitCodeProcess(process.p,&code);c.result.code=static_cast<int>(code);
#else
    int fd[2];
#ifdef __linux__
    if(pipe2(fd,O_CLOEXEC)<0){c.result.output="Unable to create process pipe";return c.result;}
#else
    if(pipe(fd)<0){c.result.output="Unable to create process pipe";return c.result;}
    fcntl(fd[0],F_SETFD,FD_CLOEXEC);fcntl(fd[1],F_SETFD,FD_CLOEXEC);
#endif
    std::vector<char*> argv;for(auto& a:args)argv.push_back(const_cast<char*>(a.c_str()));argv.push_back(nullptr);
    pid_t pid=fork();
    if(pid==0){
        dup2(fd[1],STDOUT_FILENO);dup2(fd[1],STDERR_FILENO);close(fd[0]);close(fd[1]);
        int n=open("/dev/null",O_RDONLY);if(n>=0){dup2(n,STDIN_FILENO);close(n);}
        execvp(argv[0],argv.data());_exit(127);
    }
    close(fd[1]);if(pid<0){close(fd[0]);c.result.output="fork failed";return c.result;}
    fcntl(fd[0],F_SETFL,fcntl(fd[0],F_GETFL)|O_NONBLOCK);
    bool finished=false,eof=false,terminated=false;int status=0;
    while(!finished||!eof){
        for(;;){
            auto n=read(fd[0],buf.data(),buf.size());
            if(n>0)c.add(buf.data(),static_cast<size_t>(n));
            else{if(n==0)eof=true;break;}
            if(stop()&&!terminated&&!finished){kill(pid,SIGKILL);terminated=true;}
        }
        if(!finished){auto w=waitpid(pid,&status,WNOHANG);finished=w==pid;}
        if(stop()&&!terminated&&!finished){kill(pid,SIGKILL);terminated=true;}
        if(finished&&eof)break;
        pollfd p{fd[0],POLLIN|POLLHUP,0};poll(&p,1,30);
    }
    close(fd[0]);c.result.code=WIFEXITED(status)?WEXITSTATUS(status):128+(WIFSIGNALED(status)?WTERMSIG(status):0);
#endif
    c.finish();return c.result;
}
}
