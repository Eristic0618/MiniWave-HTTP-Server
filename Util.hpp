#pragma once 

#include <iostream>
#include <string>
#include <sys/types.h>
#include <sys/socket.h>

//工具类
class Util
{
    public:
        static int ReadLine(int sock, std::string &out) //将请求拆分成行信息
        {
            char ch = 'X'; //任意不为行分隔符的字符
            while(ch != '\n')
            {
                ssize_t s = recv(sock, &ch, 1, 0);
                if(s > 0) //读取成功
                {
                    if(ch == '\r')
                    {
                        recv(sock, &ch, 1, MSG_PEEK); //窥探
                        if(ch == '\n') //结尾的行分隔符有两个
                        {
                           recv(sock, &ch, 1, 0); //直接读取
                        }
                        else //结尾的行分隔符只有\r
                        {
                            ch = '\n';
                        }
                    }
                    out.push_back(ch);
                }
                else if(s == 0) //链接关闭 
                {
                    return 0;
                }
                else //出错 
                {
                    return -1;
                }
            }
            return out.size();
        }

        static bool CutString(const std::string &target, std::string &sub1_out, std::string &sub2_out, std::string sep)
        {
            size_t pos = target.find(sep);
            if(pos != std::string::npos)
            {
                sub1_out = target.substr(0, pos);
                sub2_out = target.substr(pos + sep.size());
                return true;
            }
            return false;
        }
};
