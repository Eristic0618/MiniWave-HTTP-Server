#pragma once

#include <iostream>
#include <sstream>
#include <string>
#include <vector>
#include <unordered_map>
#include <cstdlib>
#include <unistd.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/sendfile.h>
#include <sys/wait.h>
#include <algorithm>
#include "Log.hpp"
#include "Util.hpp"

#define SEP ": "
#define WEB_ROOT "wwwroot"
#define HOME_PAGE "index.html"
#define HTTP_VERSION "HTTP/1.0"
#define LINE_END "\r\n"
#define PAGE_404 "404.html"

#define OK 200
#define BAD_REQUEST 400
#define NOT_FOUND 404
#define SERVER_ERROR 500

static std::string Code2Desc(int code)
{
    std::string desc;
    switch(code)
    {
        case 200:
            desc = "OK";
            break;
        case 404:
            desc = "Not Found";
            break;
        default:
            break;
    }
    return desc;
}

static std::string Suffix2Desc(const std::string &suffix) //后缀转化Content-Type
{
    static std::unordered_map<std::string, std::string> suffix2desc = {
        {".html", "text/html"},
        {".css", "text/css"},
        {".js", "application/javascript"},
        {".jpg", "application/x-jpg"},
        {".xml", "application/xml"},
        {".mp3", "audio/mp3"},    
    };

    auto iter = suffix2desc.find(suffix);
    if(iter != suffix2desc.end())
    {
        return iter->second;
    }
    return "text/html";
}

class HttpRequest 
{
    public:
        std::string request_line; //请求行
        std::vector<std::string> request_header; //请求报头
        std::string blank; //空行
        std::string request_body; //请求正文

        //解析请求行
        std::string method; //请求方法
        std::string uri; //URI
        std::string version;

        //解析请求报头
        std::unordered_map<std::string, std::string> header_kv;
        int content_length;
        
        std::string path; //路径
        std::string suffix; //资源后缀
        std::string query_string;

        bool cgi;
        int size; //请求资源的大小
    public:
        HttpRequest():content_length(0), cgi(false){}
        ~HttpRequest(){}
};

class HttpResponse
{
    public:
        std::string status_line; //状态行
        std::vector<std::string> response_header; //响应报头
        std::string blank; //空行
        std::string response_body; //响应正文

        int status_code; //状态码
        int fd;
    public:
        HttpResponse()
            :blank(LINE_END)
            ,status_code(OK)
            ,fd(-1)
        {}
        ~HttpResponse(){}
};

//IO通信
class EndPoint
{
    private:
        int sock;
        HttpRequest http_request;
        HttpResponse http_response;
        bool stop;
    private:
        bool RecvHttpRequestLine() //读取请求行
        {
            auto &line = http_request.request_line;
            if(Util::ReadLine(sock, line) > 0)
            {
                line.resize(line.size()-1);
                LOG(INFO, http_request.request_line); 
            }
            else //读取出错
            {
                stop = true;
            }
            return stop;
        }

        bool RecvHttpRequestHeader() //读取请求报头和空行
        {
            std::string line;
            while(true)
            {
                line.clear();
                if(Util::ReadLine(sock, line) <= 0) //读取出错
                {
                    stop = true;
                    break;
                }
                if(line == "\n")
                {
                    http_request.blank = line;
                    break;
                }
                line.resize(line.size()-1);
                http_request.request_header.push_back(line);
                LOG(INFO, line);
            }   
            return stop;
        }

        void ParseHttpRequestLine() //解析请求行
        {
            auto &line = http_request.request_line;
            std::stringstream ss(line);
            ss >> http_request.method >> http_request.uri >> http_request.version;
            auto &method = http_request.method;
            std::transform(method.begin(), method.end(), method.begin(), ::toupper); //转成全大写
        }

        void ParseHttpRequestHeader() //解析请求报头
        {
            std::string key;
            std::string value;
            for(auto &iter : http_request.request_header)
            {
                if(Util::CutString(iter, key, value, SEP))
                {
                    http_request.header_kv.insert({key, value});
                }
            }
        }

        bool IsNeedRecvHttpRequestBody()
        {
            auto &method = http_request.method;
            if(method == "POST") //有正文
            {
                auto &header_kv = http_request.header_kv;
                auto iter = header_kv.find("Content-Length");
                if(iter != header_kv.end())
                {
                    LOG(INFO, "Post Method, Content-Length: " + iter->second);
                    http_request.content_length = atoi(iter->second.c_str());
                    return true;
                }
            }
            return false;
        }

        bool RecvHttpRequestBody() //读取请求正文
        {
            if(IsNeedRecvHttpRequestBody())
            {
                int content_length = http_request.content_length;
                auto &body = http_request.request_body;

                char ch = 0;
                while(content_length)
                {
                    ssize_t s = recv(sock, &ch, 1, 0);
                    if(s > 0)
                    {
                        body.push_back(ch);
                        content_length--;
                    }
                    else //错误
                    {
                        stop = true;
                        break;
                    }
                }
                LOG(INFO, body);
            }
            return stop;
        }

        int ProcessCgi()
        {
            LOG(INFO, "processcgi method");
            
            int code = OK;
            auto &method = http_request.method;
            auto &query_string = http_request.query_string; //GET
            auto &body_text = http_request.request_body; //POST
            auto &bin = http_request.path; //待执行的目标程序
            int content_length = http_request.content_length;
            auto &response_body = http_response.response_body;

            std::string query_string_env;
            std::string method_env;
            std::string content_length_env;

            //进程间通信:站在父进程角度
            int input[2];
            int output[2];
            
            //创建匿名管道
            if(pipe(input) < 0)
            {
                LOG(ERROR, "pipe input error!");
                code = SERVER_ERROR;
                return code;  
            }
            if(pipe(output) < 0)
            {
                LOG(ERROR, "pipe output error!");
                code = SERVER_ERROR;
                return code;
            }

            //创建子进程避免httpserver进程被影响
            pid_t pid = fork();
            if(pid == 0) //子进程执行CGI程序
            {
                //子进程从input写从output读，则关闭input读和output写
                close(input[0]);
                close(output[1]);
                
                method_env = "METHOD=";
                method_env += method;

                putenv((char*)method_env.c_str());

                if(method == "GET")
                {
                    //通过环境变量使CGI程序获取参数
                    query_string_env = "QUERY_STRING=";
                    query_string_env += query_string;
                    putenv((char*)query_string_env.c_str());
                    LOG(INFO, "Get Method, Add Query_String Env");
                }
                else if(method == "POST")
                {
                    content_length_env = "CONTENT_LENGTH=";
                    content_length_env += std::to_string(content_length);
                    putenv((char*)content_length_env.c_str());
                    LOG(INFO, "Post Method, Add Content_Length Env");
                }
                else 
                {
                    //Do Nothing
                }
                
                std::cout << "bin : " << bin << std::endl;

                //程序替换后原子进程数据被替换，无法获取input和output
                //重定向
                dup2(output[0], 0); 
                dup2(input[1], 1);
                //重定向后，替换后的子进程从标准输入读即为从output读，向标准输出写即为向input写

                execl(bin.c_str(), bin.c_str(), nullptr); //程序替换
                exit(1);
            }
            else if(pid < 0) //创建失败
            {
                LOG(ERROR, "fork error!");
                return 404;
            }
            else 
            {
                //父进程从input读从output写，则关闭input写和output读
                close(input[1]);
                close(output[0]);
            
                if(method == "POST")
                {
                    const char* start = body_text.c_str();
                    int total = 0;
                    int size = 0;
                    //数据写入output管道
                    while(total < content_length && (size = write(output[1], start + total, body_text.size() - total)) > 0)
                    {
                        total += size;
                    }
                }
                
                //读取子进程返回的结果,属于响应正文部分
                char ch = 0;
                while(read(input[0], &ch, 1) > 0)
                {
                    response_body.push_back(ch); //插入到响应正文
                }

                int status = 0;
                pid_t ret = waitpid(pid, &status, 0); //等待子进程
                if(ret == pid) //等待成功
                {
                    if(WIFEXITED(status)) //子进程正常退出
                    {
                        if(WEXITSTATUS(status) == 0) //子进程退出时状态码正常
                        {
                            code = OK;
                        }
                        else 
                        {
                            code = BAD_REQUEST;
                        }
                    }
                    else 
                    {
                        code = SERVER_ERROR;
                    }
                }

                close(input[0]);
                close(output[1]);
            }
            return code;
        }

        void HandlerError(std::string page)
        {
            http_request.cgi = false;
            http_response.fd = open(page.c_str(), O_RDONLY); //打开错误文件
            if(http_response.fd > 0)
            {
                struct stat st;
                stat(page.c_str(), &st);
                http_request.size = st.st_size;

                std::string line = "Content-Type: text/html";
                line += LINE_END;
                http_response.response_header.push_back(line);

                line = "Content-Length: ";
                line += std::to_string(st.st_size);
                line += LINE_END;
                http_response.response_header.push_back(line);
            }
        }

        int ProcessNonCgi() 
        {
            http_response.fd = open(http_request.path.c_str(), O_RDONLY); //打开目标文件
            if(http_response.fd >= 0)
            {
                LOG(INFO, http_request.path + " open success!");
                return OK;
            }
            return NOT_FOUND;
        }

        void BuildOkResponse()
        {
            std::string line = "Content-Type: ";
            line += Suffix2Desc(http_request.suffix);
            line += LINE_END;
            http_response.response_header.push_back(line);

            line = "Content-Length: ";
            if(http_request.cgi)
            {
                line += std::to_string(http_response.response_body.size()); 
            }
            else 
            {
                line += std::to_string(http_request.size);
            }
            line += LINE_END;
            http_response.response_header.push_back(line);
        }

        void BuildHttpResponseHelper()
        {
            auto &code = http_response.status_code;

            //构建状态行
            auto &status_line = http_response.status_line;
            status_line += HTTP_VERSION;
            status_line += " ";
            status_line += std::to_string(code);
            status_line += " ";
            status_line += Code2Desc(code);
            status_line += LINE_END;

            //构建响应
            std::string path = WEB_ROOT;
            path += "/";
            switch(code)
            {
                case OK:
                    BuildOkResponse();
                    break;
                case NOT_FOUND:
                    path += PAGE_404;
                    HandlerError(path);
                    break;
                case BAD_REQUEST: 
                    path += PAGE_404; //占位
                    HandlerError(path);
                    break;
                case SERVER_ERROR:
                    path += PAGE_404;
                    HandlerError(path);
                    break;
                default:
                    break;
            }
        }
    
    public:
        EndPoint(int _sock)
            :sock(_sock)
            ,stop(false)
        {}

        bool IsStop()
        {
            return stop;
        }

        void RecvHttpRequest() //读取请求
        {
            if((!RecvHttpRequestLine()) && (!RecvHttpRequestHeader()))
            {
                ParseHttpRequestLine();
                ParseHttpRequestHeader(); 
                RecvHttpRequestBody();
            }
        }

        void BuildHttpResponse() //构建响应
        {
            std::string _path;
            struct stat st;            
            std::size_t found = 0;
            auto &code = http_response.status_code; 
            if(http_request.method != "GET" && http_request.method != "POST")
            {
                //非法请求
                std::cout << "method: " << http_request.method << std::endl;
                LOG(WARNING, "method is not right");
                code = BAD_REQUEST;
                goto END;
            }
            if(http_request.method == "GET") //GET请求
            {
                size_t pos = http_request.uri.find("?");
                if(pos != std::string::npos) //带参
                {
                    Util::CutString(http_request.uri, http_request.path, http_request.query_string, "?"); //分离参数和路径  
                    http_request.cgi = true;
                }
                else 
                {
                    http_request.path = http_request.uri;
                }
            }
            else if(http_request.method == "POST") //POST请求 
            {
                http_request.cgi = true;
                http_request.path = http_request.uri;
            }
            else 
            {
                //Do Nothing 
            }
            _path = http_request.path;
            http_request.path = WEB_ROOT;
            http_request.path += _path;
            if(http_request.path[http_request.path.size()-1] == '/') //没有指定资源 
            {
                http_request.path += HOME_PAGE; //默认首页
            }
            if(stat(http_request.path.c_str(), &st) == 0) //目标资源存在
            {
                if(S_ISDIR(st.st_mode)) //目标资源是目录
                {
                    http_request.path += "/";
                    http_request.path += HOME_PAGE;
                    stat(http_request.path.c_str(), &st);
                }
                if((st.st_mode & S_IXUSR) || (st.st_mode & S_IXGRP) || (st.st_mode & S_IXOTH)) //目标资源是可执行文件
                {
                    http_request.cgi = true;
                }
                http_request.size = st.st_size;
            }
            else //目标资源不存在 
            {
                LOG(WARNING, http_request.path + " Not Found!");
                code = NOT_FOUND;
                goto END;
            }

            //提取后缀
            found = http_request.path.rfind(".");
            if(found == std::string::npos) //无后缀
            {
               http_request.suffix = ".html"; //默认html
            }
            else 
            {
                http_request.suffix = http_request.path.substr(found);
            }

            if(http_request.cgi) //执行CGI
            {
                code = ProcessCgi();
            }
            else //非CGI
            {
                code = ProcessNonCgi(); //GET方法、不带参、目标资源存在：构建HTTP响应并返回静态网页
            }
END:
            BuildHttpResponseHelper();
        }

        void SendHttpResponse() //发送响应
        {
            //状态行
            send(sock, http_response.status_line.c_str(), http_response.status_line.size(), 0);
            //报头
            for(auto iter : http_response.response_header)
            {
                send(sock, iter.c_str(), iter.size(), 0);
            }
            //空行
            send(sock, http_response.blank.c_str(), http_response.blank.size(), 0);

            //正文
            if(http_request.cgi)
            {
                auto &response_body = http_response.response_body;
                size_t size = 0;
                size_t total = 0;
                const char* start = response_body.c_str();
                while(total < response_body.size() && (size = send(sock, start + total, response_body.size() - total, 0)) > 0)
                {
                    total += size;
                }
            }
            else 
            {
                sendfile(sock, http_response.fd, nullptr, http_request.size);
                close(http_response.fd);
            }   
        }

        ~EndPoint()
        {
            close(sock);
        }
};

//#define DEBUG 1

class CallBack
{
    public:
        CallBack()
        {}

        void operator()(int sock)
        {
            HandlerRequest(sock);
        }
    
        void HandlerRequest(int sock) //处理请求
        {
            LOG(INFO, "Hander Request Begin");
#ifdef DEBUG 
            //For Test
            char buffer[4096];
            recv(sock, buffer, sizeof(buffer), 0);
            std::cout << "-------------begin---------------" << std::endl;
            std::cout << buffer << std::endl;
            std::cout << "--------------end----------------" << std::endl;
#else
            EndPoint* ep = new EndPoint(sock);
            ep->RecvHttpRequest();
            if(!ep->IsStop())
            {
                LOG(INFO, "Recv No Error, Begin Build And Send");
                ep->BuildHttpResponse();
                ep->SendHttpResponse();
            }
            else 
            {
                LOG(WARNING, "Recv Error, Stop Build And Send");
            }
            delete ep;
#endif 
            LOG(INFO, "Hander Request End");
        }

        ~CallBack()
        {}
};

