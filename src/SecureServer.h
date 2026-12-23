#pragma once
#include <WebServer.h>
#include <esp_https_server.h>

// Keep the existing Arduino Digest validator and form decoder. Only the
// Espressif TLS listener is started. All application callbacks run on loop().
class SecureServer : private WebServer {
    using Handler=void(*)();
    struct Route {const char* path; int method; Handler fn;};
    Route routes[10]{};
    unsigned count=0;
    Handler fallback=nullptr;
    httpd_handle_t listener=nullptr;
    httpd_req_t* request=nullptr;
    QueueHandle_t inbox=nullptr;
    SemaphoreHandle_t done=nullptr;
    String keys[8],values[8];
    unsigned headers=0;
    IPAddress local,remote;
    static esp_err_t receive(httpd_req_t*);
    void dispatch();
public:
    SecureServer(): WebServer(0) {}
    using WebServer::arg;
    using WebServer::hasArg;
    using WebServer::header;
    using WebServer::collectHeaders;
    using WebServer::authenticate;
    IPAddress localIP() const { return local; }
    IPAddress remoteIP() const { return remote; }
    void on(const char* path,int method,Handler fn) {
        if (count<10) routes[count++]={path,method,fn};
    }
    void onNotFound(Handler fn) { fallback=fn; }
    bool start();
    void stop();
    void handleClient() override;
    void sendHeader(const String&,const String&,bool=false);
    void send(int,const char*,const String&);
    void challenge();
};
