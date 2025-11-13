#pragma once 

#include <iostream>
#include <queue>
#include <pthread.h>
#include "Log.hpp"
#include "Task.hpp"

#define NUM 6

class ThreadPool
{
    private:
        std::queue<Task> task_queue; //任务队列
        int num; //线程数量
        bool stop; //运行状态
        pthread_mutex_t lock; //互斥锁
        pthread_cond_t cond; //条件变量

        ThreadPool(int _num = NUM)
            :num(_num)
            ,stop(false)
        {
            pthread_mutex_init(&lock, nullptr);
            pthread_cond_init(&cond, nullptr);
        }

        ThreadPool(const ThreadPool &)
        {}

        static ThreadPool *single_instance;
    
    public:
        static ThreadPool* getinstance()
        {
            static pthread_mutex_t _mutex = PTHREAD_MUTEX_INITIALIZER;
            if(single_instance == nullptr)
            {
                pthread_mutex_lock(&_mutex);
                if(single_instance == nullptr)
                {
                    single_instance = new ThreadPool();
                    single_instance->InitThreadPool();
                }
                pthread_mutex_unlock(&_mutex);
            }
            return single_instance;
        }

        bool IsStop()
        {
            return stop;
        }

        bool TaskQueueIsEmpty()
        {
            return task_queue.size() == 0 ? true : false;
        }

        void Lock()
        {
            pthread_mutex_lock(&lock);
        }

        void Unlock()
        {
            pthread_mutex_unlock(&lock);
        }

        void ThreadWait()
        {
            pthread_cond_wait(&cond, &lock);
        }

        void ThreadWakeup() //唤醒线程
        {
            pthread_cond_signal(&cond);
        }

        static void *ThreadRoutine(void *args) //例程
        {
            ThreadPool *tp = (ThreadPool*)args;

            while(true)
            {
                Task t;
                tp->Lock(); //任务队列是临界资源，加锁保证互斥共享
                while(tp->TaskQueueIsEmpty()) //任务队列为空
                {
                    tp->ThreadWait(); 
                }
                tp->PopTask(t); //拿取任务
                tp->Unlock();
                t.ProcessOn(); //处理任务
            }
        }

        bool InitThreadPool() //初始化线程池
        {
            for(int i = 0; i < num; i++)
            {
                pthread_t tid;
                if(pthread_create(&tid, nullptr, ThreadRoutine, this) != 0) //创建线程失败
                {
                    LOG(FATAL, "create thread pool error!"); 
                    return false;
                }
            }
            LOG(INFO, "create thread pool success!");
            return true;
        }

        void PushTask(const Task &task)
        {
            Lock(); 
            task_queue.push(task);
            Unlock();
            ThreadWakeup();
        }

        void PopTask(Task &task)
        {
            task = task_queue.front();
            task_queue.pop();
        }

        ~ThreadPool()
        {
            pthread_mutex_destroy(&lock);
            pthread_cond_destroy(&cond);
        }
};

ThreadPool* ThreadPool::single_instance = nullptr; 
