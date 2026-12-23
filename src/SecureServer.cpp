#include "SecureServer.h"
#include "DeviceTLS.h"
#include <lwip/sockets.h>

bool SecureServer::start() {
    if (listener) return true;
    if (!inbox) inbox=xQueueCreate(1,sizeof(httpd_req_t*));
    if (!done) done=xSemaphoreCreateBinary();
    if (!inbox || !done) return false;
    collectHeaders(nullptr,0);
    httpd_ssl_config_t conf=HTTPD_SSL_CONFIG_DEFAULT();
    conf.httpd.max_open_sockets=1;
    conf.httpd.uri_match_fn=httpd_uri_match_wildcard;
    conf.httpd.recv_wait_timeout=4;
    conf.cacert_pem=(const uint8_t*)certificate;
    conf.cacert_len=sizeof(certificate);
    conf.prvtkey_pem=(const uint8_t*)privateKey;
    conf.prvtkey_len=sizeof(privateKey);
    if (httpd_ssl_start(&listener,&conf)!=ESP_OK) {
        listener=nullptr;
        return false;
    }
    for (auto method:{HTTP_GET,HTTP_POST}) {
        httpd_uri_t uri{};
        uri.uri="/*"; uri.method=method; uri.handler=receive; uri.user_ctx=this;
        if (httpd_register_uri_handler(listener,&uri)!=ESP_OK) {
            stop(); return false;
        }
    }
    return true;
}
void SecureServer::stop() {
    if (listener) httpd_ssl_stop(listener);
    listener=nullptr;
    _snonce=""; _sopaque="";
}
// The server task owns request memory. Cancel unclaimed work during shutdown.
// Once claimed, only loop() can stop the listener, after signalling completion.
esp_err_t SecureServer::receive(httpd_req_t* req) {
    auto& self=*static_cast<SecureServer*>(req->user_ctx);
    if (!xQueueSend(self.inbox,&req,0)) return ESP_FAIL;
    if (!xSemaphoreTake(self.done,pdMS_TO_TICKS(500))) {
        if (xQueueReceive(self.inbox,&req,0)) return ESP_FAIL;
        xSemaphoreTake(self.done,portMAX_DELAY);
    }
    return ESP_FAIL; // close after one response
}
void SecureServer::handleClient() {
    if (!listener || !xQueueReceive(inbox,&request,0)) return;
    headers=0;
    dispatch();
    _currentHeaders[0].value="";
    _parseArguments("");
    request=nullptr;
    xSemaphoreGive(done);
}
void SecureServer::dispatch() {
    int fd=httpd_req_to_sockfd(request);
    auto address=[fd](bool peer,IPAddress& result) {
        sockaddr_storage addr{};
        socklen_t len=sizeof(addr);
        auto ptr=reinterpret_cast<sockaddr*>(&addr);
        if (peer ? getpeername(fd,ptr,&len) : getsockname(fd,ptr,&len)) return false;
        if (addr.ss_family==AF_INET) {
            result=IPAddress(reinterpret_cast<sockaddr_in*>(ptr)->sin_addr.s_addr);
            return true;
        }
        if (addr.ss_family==AF_INET6) {
            auto& ip=reinterpret_cast<sockaddr_in6*>(ptr)->sin6_addr;
            static const uint8_t prefix[12]={0,0,0,0,0,0,0,0,0,0,255,255};
            if (memcmp(ip.s6_addr,prefix,sizeof(prefix))) return false;
            result=IPAddress(ip.s6_addr+12);
            return true;
        }
        return false;
    };
    if (!address(false,local) || !address(true,remote)) return;
    char auth[768]={};
    if (httpd_req_get_hdr_value_str(request,"Authorization",auth,sizeof(auth))==ESP_OK)
        _currentHeaders[0].value=auth;
    _currentMethod=(HTTPMethod)request->method;
    _currentUri=request->uri;
    String body;
    if (_currentMethod==HTTP_POST) {
        char type[96]={};
        if (!request->content_len || request->content_len>1024 ||
            httpd_req_get_hdr_value_str(request,"Content-Type",type,sizeof(type))!=ESP_OK ||
            !String(type).startsWith("application/x-www-form-urlencoded") ||
            !body.reserve(request->content_len)) return send(400,"text/plain","Invalid form");
        unsigned fields=1;
        const uint32_t started=millis();
        while (body.length()<request->content_len) {
            char chunk[128];
            int n=httpd_req_recv(request,chunk,std::min(sizeof(chunk),request->content_len-body.length()));
            if (n<=0 || millis()-started>5000) return;
            for (int i=0;i<n;i++) {
                if (!chunk[i] || (chunk[i]=='&' && ++fields>10))
                    return send(400,"text/plain","Invalid form");
                body+=chunk[i];
            }
        }
        for (unsigned i=0;i<body.length();i++) {
            if (body[i]!='%') continue;
            if (i+2>=body.length() || !isxdigit((unsigned char)body[i+1]) ||
                !isxdigit((unsigned char)body[i+2]) || (body[i+1]=='0' && body[i+2]=='0'))
                return send(400,"text/plain","Invalid encoding");
            i+=2;
        }
    }
    _parseArguments(body);
    for (int i=0;i<_currentArgCount;i++)
        for (int j=0;j<i;j++)
            if (_currentArgs[i].key==_currentArgs[j].key)
                return send(400,"text/plain","Duplicate field");
    for (unsigned i=0;i<count;i++) {
        if (routes[i].method==request->method && _currentUri==routes[i].path)
            return routes[i].fn();
    }
    if (fallback) fallback();
}
void SecureServer::sendHeader(const String& k,const String& v,bool) {
    for (unsigned i=0;i<headers;i++) if (keys[i]==k) {values[i]=v; return;}
    if (headers<8) {keys[headers]=k; values[headers++]=v;}
}
void SecureServer::send(int code,const char* type,const String& body) {
    String status=String(code)+" "+_responseCodeToString(code);
    httpd_resp_set_status(request,status.c_str());
    httpd_resp_set_type(request,type);
    sendHeader("Connection","close");
    sendHeader("Cache-Control","no-store");
    sendHeader("X-Frame-Options","DENY");
    for (unsigned i=0;i<headers;i++)
        httpd_resp_set_hdr(request,keys[i].c_str(),values[i].c_str());
    httpd_resp_send(request,body.c_str(),body.length());
}
void SecureServer::challenge() {
    _srealm="FerroCave";
    _snonce=_getRandomHexString();
    _sopaque=_getRandomHexString();
    sendHeader("WWW-Authenticate","Digest realm=\"FerroCave\", qop=\"auth\", nonce=\""+
        _snonce+"\", opaque=\""+_sopaque+"\"");
    send(401,"text/plain","Administrator login required");
}
