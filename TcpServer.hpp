#pragma once

#include <iostream>
#include <cstdlib>
#include <sys/socket.h>
#include <sys/types.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <cstring>
#include <pthread.h>
#include "Log.hpp"

#define BACKLOG 5

class TcpServer
{
    private:
        int port;
        int listen_sock; //监听套接字
        static TcpServer* svr;

    private:
        TcpServer(int _port)
            :port(_port)
            ,listen_sock(-1)
        {}

        TcpServer(const TcpServer& s)
        {}

    public:
        static TcpServer *getinstance(int port) //加锁懒汉式单例
        {
            static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER; //多线程互斥锁
            if(nullptr == svr)
            {
                pthread_mutex_lock(&lock); //加锁
                if(nullptr == svr)
                {
                    svr = new TcpServer(port);
                    svr->InitServer();
                }
                pthread_mutex_unlock(&lock); //解锁
            }
            return svr;
        }

        void InitServer()
        {
            Socket();
            Bind();
            Listen();
            LOG(INFO, "tcp_server init success");
        }

        void Socket()
        {
            listen_sock = socket(AF_INET, SOCK_STREAM, 0);
            if(listen_sock < 0)
            {
                LOG(FATAL, "socket error!");
                exit(1);
            }
            int opt = 1;
            setsockopt(listen_sock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)); //地址复用
            LOG(INFO, "create socket success");
        }

        void Bind() //绑定
        {
            struct sockaddr_in local;
            memset(&local, 0, sizeof(local));
            local.sin_family = AF_INET;
            local.sin_port = htons(port);
            local.sin_addr.s_addr = INADDR_ANY; //云服务器不能直接绑定公网IP
            
            if(bind(listen_sock, (struct sockaddr*)&local, sizeof(local)) < 0)
            {
                LOG(FATAL, "bind error!");
                exit(2);
            }
            LOG(INFO, "bind socket success");
        }

        void Listen() //监听
        {
            if(listen(listen_sock, BACKLOG) < 0)
            {
                LOG(FATAL, "listen socket error!");
                exit(3);
            }
            LOG(INFO, "listen socket success");
        }

        int Sock()
        {
            return listen_sock;
        }

        ~TcpServer()
        {
            if(listen_sock >= 0)
                close(listen_sock);
        }
};

TcpServer* TcpServer::svr = nullptr;









