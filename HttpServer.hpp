#pragma once

#include <iostream>
#include <pthread.h>
#include <signal.h>
#include "TcpServer.hpp"
#include "Log.hpp"
#include "Task.hpp"
#include "ThreadPool.hpp"

#define PORT 8081

class HttpServer
{
    private:
        int port;
        bool stop;
    public:
        HttpServer(int _port = PORT)
            :port(_port)
            ,stop(false)
        {}

        void InitServer()
        {
            signal(SIGPIPE, SIG_IGN); //忽略SIGPIPE避免写入时出错导致server崩溃
        }

        void Loop()
        {
            TcpServer* tsvr = TcpServer::getinstance(port);
            LOG(INFO, "Loop begin");
            while(!stop) 
            {
                //获取新链接
                struct sockaddr_in peer;
                socklen_t len = sizeof(peer);
                int sock = accept(tsvr->Sock(), (struct sockaddr*)&peer, &len);
                if(sock < 0)
                {
                    continue;
                }
                LOG(INFO, "Get a new link");
                Task task(sock); //构建任务
                ThreadPool::getinstance()->PushTask(task); //进入任务队列
            }
        }

        ~HttpServer()
        {}
};


