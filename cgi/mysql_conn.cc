#include <iostream>
#include "mysql.h"

int main()
{
    MYSQL conn;
    mysql_init(&conn);
    if(nullptr == mysql_real_connect(&conn, "127.0.0.1", "http_test", "12345678", "http_test", 3306, nullptr, 0))
    {
        std::cerr << "connect error!" << std::endl;
        return 1;
    }
    
    std::cerr << "connect success" << std::endl;

    mysql_close(&conn);
    
    return 0;
}
