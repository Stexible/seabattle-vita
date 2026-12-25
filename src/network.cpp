#include "network.hpp"

#include <curl/curl.h>
#include <psp2/net/net.h>
#include <psp2/net/netctl.h>
#include <psp2/sysmodule.h>

#include <cerrno>
#include <fcntl.h>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <thread>
#include <mutex>
#include <vector>

namespace {

constexpr const char* kApiBase = "https://seabattle.duckdns.org:3001";
constexpr const char* kCaBundle = "app0:assets/cacert.pem";
constexpr std::size_t kNetMemorySize = 1024 * 1024;
constexpr std::size_t kMaxResponseSize = 1024 * 1024;

void* g_netMemory = nullptr;
bool g_netModuleLoaded = false;
bool g_netInitialized = false;
bool g_netCtlInitialized = false;
bool g_curlInitialized = false;
std::mutex g_initMutex;

size_t writeBody(char* data, size_t size, size_t count, void* userdata) {
    const size_t bytes = size * count;
    auto* output = static_cast<std::string*>(userdata);
    if (!output || bytes > kMaxResponseSize - output->size()) return 0;
    output->append(data, bytes);
    return bytes;
}

size_t readHeaders(char* data, size_t size, size_t count, void* userdata) {
    const size_t bytes = size * count;
    auto* cookie = static_cast<std::string*>(userdata);
    if (!cookie || bytes < 11) return bytes;

    constexpr char prefix[] = "Set-Cookie:";
    if (std::strncmp(data, prefix, sizeof(prefix) - 1) != 0) return bytes;

    const std::string header(data, bytes);
    const std::string key = "connect.sid=";
    const auto start = header.find(key);
    if (start == std::string::npos) return bytes;
    const auto valueStart = start + key.size();
    const auto end = header.find(';', valueStart);
    *cookie = header.substr(valueStart, end == std::string::npos
        ? std::string::npos : end - valueStart);
    return bytes;
}

} // namespace

extern "C" {
// SceNet does not implement F_SETFD. libcurl treats that unsupported call as
// fatal, so accept this one operation while leaving other unsupported calls
// explicitly unavailable.
int __wrap_fcntl(int, int command, ...) {
    if (command == F_SETFD) return 0;
    errno = ENOSYS;
    return -1;
}
}

namespace naval_net {

bool initialize(std::string& error) {
    std::lock_guard<std::mutex> initLock(g_initMutex);
    if (g_curlInitialized) return true;

    int result = sceSysmoduleLoadModule(SCE_SYSMODULE_NET);
    if (result < 0) {
        error = "Не удалось загрузить сетевой модуль Vita";
        return false;
    }
    g_netModuleLoaded = true;

    g_netMemory = std::malloc(kNetMemorySize);
    if (!g_netMemory) {
        error = "Недостаточно памяти для сетевого стека";
        shutdown();
        return false;
    }

    SceNetInitParam netParams{};
    netParams.memory = g_netMemory;
    netParams.size = static_cast<int>(kNetMemorySize);
    netParams.flags = 0;
    result = sceNetInit(&netParams);
    if (result < 0) {
        error = "Не удалось инициализировать сетевой стек Vita";
        shutdown();
        return false;
    }
    g_netInitialized = true;

    result = sceNetCtlInit();
    if (result < 0) {
        error = "Не удалось инициализировать управление сетью Vita";
        shutdown();
        return false;
    }
    g_netCtlInitialized = true;

    const CURLcode curlResult = curl_global_init(CURL_GLOBAL_DEFAULT);
    if (curlResult != CURLE_OK) {
        error = "Не удалось инициализировать HTTPS-клиент";
        shutdown();
        return false;
    }
    g_curlInitialized = true;
    return true;
}

void shutdown() {
    if (g_curlInitialized) {
        curl_global_cleanup();
        g_curlInitialized = false;
    }
    if (g_netCtlInitialized) {
        sceNetCtlTerm();
        g_netCtlInitialized = false;
    }
    if (g_netInitialized) {
        sceNetTerm();
        g_netInitialized = false;
    }
    if (g_netModuleLoaded) {
        sceSysmoduleUnloadModule(SCE_SYSMODULE_NET);
        g_netModuleLoaded = false;
    }
    std::free(g_netMemory);
    g_netMemory = nullptr;
}

bool request(const std::string& method,
             const std::string& path,
             const std::string& jsonBody,
             const std::string& sessionCookie,
             HttpResponse& response,
             std::string& error) {
    response = {};
    if (!g_curlInitialized) {
        error = "Сетевой клиент ещё не инициализирован";
        return false;
    }
    if (path.empty() || path.front() != '/') {
        error = "Некорректный адрес API";
        return false;
    }

    CURL* curl = curl_easy_init();
    if (!curl) {
        error = "Не удалось создать HTTPS-запрос";
        return false;
    }

    const std::string url = std::string(kApiBase) + path;
    char errorBuffer[CURL_ERROR_SIZE]{};
    struct curl_slist* headers = nullptr;
    headers = curl_slist_append(headers, "Accept: application/json");
    if (method == "POST") {
        headers = curl_slist_append(headers, "Content-Type: application/json");
    }

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "NavalStrikeVita/1.0");
    curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, errorBuffer);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeBody);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response.body);
    curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, readHeaders);
    curl_easy_setopt(curl, CURLOPT_HEADERDATA, &response.sessionCookie);
    curl_easy_setopt(curl, CURLOPT_CAINFO, kCaBundle);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 20L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 0L);

    if (!sessionCookie.empty()) {
        const std::string cookie = "connect.sid=" + sessionCookie;
        curl_easy_setopt(curl, CURLOPT_COOKIE, cookie.c_str());
    }

    if (method == "POST") {
        curl_easy_setopt(curl, CURLOPT_POST, 1L);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, jsonBody.c_str());
        curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE,
                         static_cast<long>(jsonBody.size()));
    } else if (method != "GET") {
        curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, method.c_str());
        if (!jsonBody.empty()) {
            curl_easy_setopt(curl, CURLOPT_POSTFIELDS, jsonBody.c_str());
            curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE,
                             static_cast<long>(jsonBody.size()));
        }
    }

    const CURLcode result = curl_easy_perform(curl);
    if (result == CURLE_OK) {
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &response.status);
    } else {
        error = errorBuffer[0] ? errorBuffer : curl_easy_strerror(result);
    }

    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
    return result == CURLE_OK;
}


namespace {
struct PollResponse { long status=0; std::string body; };
size_t writePollBody(char* data,size_t size,size_t count,void* userdata){
 const size_t bytes=size*count; auto*out=static_cast<std::string*>(userdata);
 if(!out||bytes>kMaxResponseSize-out->size())return 0;out->append(data,bytes);return bytes;
}
int pollProgress(void* userdata,curl_off_t,curl_off_t,curl_off_t,curl_off_t){
 auto*running=static_cast<std::atomic<bool>*>(userdata);return running&&!running->load()?1:0;
}
bool pollHttp(const std::string&method,const std::string&url,const std::string&body,
 const std::string&cookie,PollResponse&response,std::string&error,long timeout,
 std::atomic<bool>*running=nullptr){
 CURL*curl=curl_easy_init();if(!curl){error="Не удалось создать Socket.IO запрос";return false;}
 struct curl_slist*headers=nullptr;
 headers=curl_slist_append(headers,"Accept: */*");
 if(method=="POST")headers=curl_slist_append(headers,"Content-Type: text/plain;charset=UTF-8");
 const std::string cookieHeader=cookie.empty()?std::string{}:"connect.sid="+cookie;
 curl_easy_setopt(curl,CURLOPT_URL,url.c_str());
 curl_easy_setopt(curl,CURLOPT_HTTPHEADER,headers);
 curl_easy_setopt(curl,CURLOPT_USERAGENT,"NavalStrikeVita/1.0");
 curl_easy_setopt(curl,CURLOPT_WRITEFUNCTION,writePollBody);
 curl_easy_setopt(curl,CURLOPT_WRITEDATA,&response.body);
 curl_easy_setopt(curl,CURLOPT_CAINFO,kCaBundle);
 curl_easy_setopt(curl,CURLOPT_SSL_VERIFYPEER,1L);
 curl_easy_setopt(curl,CURLOPT_SSL_VERIFYHOST,2L);
 curl_easy_setopt(curl,CURLOPT_CONNECTTIMEOUT,10L);
 curl_easy_setopt(curl,CURLOPT_TIMEOUT,timeout);
 if(running){curl_easy_setopt(curl,CURLOPT_NOPROGRESS,0L);curl_easy_setopt(curl,CURLOPT_XFERINFOFUNCTION,pollProgress);curl_easy_setopt(curl,CURLOPT_XFERINFODATA,running);}
 curl_easy_setopt(curl,CURLOPT_NOSIGNAL,1L);
 curl_easy_setopt(curl,CURLOPT_FOLLOWLOCATION,0L);
 if(!cookieHeader.empty())curl_easy_setopt(curl,CURLOPT_COOKIE,cookieHeader.c_str());
 if(method=="POST"){
  curl_easy_setopt(curl,CURLOPT_POST,1L);
  curl_easy_setopt(curl,CURLOPT_POSTFIELDS,body.data());
  curl_easy_setopt(curl,CURLOPT_POSTFIELDSIZE,static_cast<long>(body.size()));
 }
 const CURLcode result=curl_easy_perform(curl);
 if(result==CURLE_OK)curl_easy_getinfo(curl,CURLINFO_RESPONSE_CODE,&response.status);
 else error=curl_easy_strerror(result);
 curl_slist_free_all(headers);curl_easy_cleanup(curl);
 return result==CURLE_OK;
}
std::string packetString(const std::string&packet,std::size_t&pos){
 if(pos>=packet.size()||packet[pos]!='"')return {};
 ++pos;std::string out;bool escaped=false;
 for(;pos<packet.size();++pos){char c=packet[pos];if(escaped){out.push_back(c);escaped=false;continue;}if(c=='\\'){escaped=true;continue;}if(c=='"'){++pos;return out;}out.push_back(c);}
 return {};
}
}
SocketIoClient::~SocketIoClient(){disconnect();}
bool SocketIoClient::connect(const std::string&sessionCookie,std::string&error){
 disconnect();
 if(!initialize(error))return false;
 cookie_=sessionCookie;
 const std::string url=std::string(kApiBase)+"/socket.io/?EIO=4&transport=polling&t=vita"+std::to_string(++requestCounter_);
 PollResponse response;
 if(!pollHttp("GET",url,"",cookie_,response,error,15))return false;
 if(response.status!=200||response.body.empty()||response.body[0]!='0'){
  error="Socket.IO handshake отклонён: HTTP "+std::to_string(response.status);return false;
 }
 const std::string key="\"sid\":\"";auto p=response.body.find(key);
 if(p==std::string::npos){error="В ответе Socket.IO нет sid";return false;}
 p+=key.size();auto e=response.body.find('"',p);
 if(e==std::string::npos){error="Некорректный sid Socket.IO";return false;}
 sid_=response.body.substr(p,e-p);
 if(!postPacket("40",error)){sid_.clear();return false;}
 running_=true;connected_=true;sendRunning_=true;
 try{
  pollThread_=std::thread(&SocketIoClient::pollLoop,this);
  sendThread_=std::thread(&SocketIoClient::sendLoop,this);
 }catch(...){running_=false;connected_=false;sendRunning_=false;sendCv_.notify_all();if(pollThread_.joinable())pollThread_.join();error="Не удалось запустить сетевые потоки";return false;}
 return true;
}
bool SocketIoClient::postPacket(const std::string&packet,std::string&error){
 std::lock_guard<std::mutex> postLock(postMutex_);
 if(sid_.empty()){error="Socket.IO не подключён";return false;}
 const std::string url=std::string(kApiBase)+"/socket.io/?EIO=4&transport=polling&sid="+sid_+"&t=vita"+std::to_string(++requestCounter_);
 PollResponse response;
 if(!pollHttp("POST",url,packet,cookie_,response,error,12))return false;
 if(response.status!=200){error="Socket.IO POST: HTTP "+std::to_string(response.status);return false;}
 return true;
}
bool SocketIoClient::emit(const std::string&event,const std::string&jsonPayload,std::string&error){
 if(!connected_||!sendRunning_){error="Нет подключения к игровому серверу";return false;}
 const std::string packet="42[\""+event+"\","+jsonPayload+"]";
 {std::lock_guard<std::mutex> lock(sendMutex_);sendQueue_.push_back({event,packet});}
 sendCv_.notify_one();
 error.clear();
 return true;
}
void SocketIoClient::sendLoop(){
 for(;;){
  std::pair<std::string,std::string> item;
  {std::unique_lock<std::mutex> lock(sendMutex_);sendCv_.wait(lock,[this]{return !sendRunning_||!sendQueue_.empty();});if(sendQueue_.empty()){if(!sendRunning_)break;continue;}item=std::move(sendQueue_.front());sendQueue_.pop_front();}
  std::string error;
  if(!postPacket(item.second,error)){
   connected_=false;running_=false;sendRunning_=false;
   {std::lock_guard<std::mutex> lock(eventsMutex_);events_.push_back({"send_error",item.first+"|"+error});}
   sendCv_.notify_all();
   break;
  }
 }
}
std::vector<SocketEvent> SocketIoClient::takeEvents(){
 std::lock_guard<std::mutex>lock(eventsMutex_);std::vector<SocketEvent>out;
 while(!events_.empty()){out.push_back(std::move(events_.front()));events_.pop_front();}
 return out;
}
void SocketIoClient::pollLoop(){
 while(running_){
  const std::string url=std::string(kApiBase)+"/socket.io/?EIO=4&transport=polling&sid="+sid_+"&t=vita"+std::to_string(++requestCounter_);
  PollResponse response;std::string error;
  if(!pollHttp("GET",url,"",cookie_,response,error,28,&running_)){
   if(running_){std::lock_guard<std::mutex>lock(eventsMutex_);events_.push_back({"transport_error",error});}
   break;
  }
  if(response.status!=200){std::lock_guard<std::mutex>lock(eventsMutex_);events_.push_back({"transport_error","HTTP "+std::to_string(response.status)});break;}
  std::size_t start=0;
  while(start<=response.body.size()){
   const auto sep=response.body.find(static_cast<char>(30),start);
   const std::string packet=response.body.substr(start,sep==std::string::npos?std::string::npos:sep-start);
   if(!packet.empty()){
    if(packet=="2"){std::string ignored;postPacket("3",ignored);}
    else if(packet.rfind("40",0)==0){std::lock_guard<std::mutex>lock(eventsMutex_);events_.push_back({"connected",packet.substr(2)});}
    else if(packet.rfind("41",0)==0){connected_=false;running_=false;std::lock_guard<std::mutex>lock(eventsMutex_);events_.push_back({"disconnected",{}});break;}
    else if(packet.rfind("44",0)==0){connected_=false;running_=false;std::lock_guard<std::mutex>lock(eventsMutex_);events_.push_back({"connect_error",packet.substr(2)});break;}
    else if(packet.rfind("42",0)==0){
     const std::string json=packet.substr(2);std::size_t pos=0;
     if(!json.empty()&&json[0]=='['){++pos;std::string name=packetString(json,pos);
      while(pos<json.size()&&(json[pos]==' '||json[pos]==','))++pos;
      if(!name.empty()){std::lock_guard<std::mutex>lock(eventsMutex_);events_.push_back({name,json.substr(pos,json.size()-pos-(json.back()==']'?1:0))});}
     }
    }
   }
   if(sep==std::string::npos)break;start=sep+1;
  }
 }
 connected_=false;running_=false;
}
void SocketIoClient::disconnect(){
 running_=false;connected_=false;sendRunning_=false;sendCv_.notify_all();
 if(sendThread_.joinable())sendThread_.join();
 if(pollThread_.joinable())pollThread_.join();
 {std::lock_guard<std::mutex> lock(sendMutex_);sendQueue_.clear();}
 if(!sid_.empty()){
  std::string ignored;postPacket("41",ignored);
 }
 sid_.clear();cookie_.clear();
}

} // namespace naval_net
