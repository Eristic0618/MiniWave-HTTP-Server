#include <iostream>
#include <string>
#include <memory>
#include "HttpServer.hpp"


static void Usage(std::string proc) //使用手册
{
    std::cout << "Usage:\n\t" << proc << " port" << std::endl; 
}

int main(int argc, char* argv[])
{
    if(argc != 2) //参数只能有端口号
    {
        Usage(argv[0]);
        exit(4);
    }
    int port = atoi(argv[1]); 
    
    std::shared_ptr<HttpServer> http_server(new HttpServer(port));

    http_server->InitServer();
    http_server->Loop();

    
    
    return 0;
}
