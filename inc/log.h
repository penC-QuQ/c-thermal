#ifndef _LOG_H_
#define _LOG_H_

#include "stdio.h"

#define log_info(...) do{ \
	printf("[Info]  (%s) (%s) : ",__FILE__,__FUNCTION__); \
	printf(__VA_ARGS__); \
}while(0)

#define log_warning(...) do{ \
	printf("[Warning]  (%s) (%s) : ",__FILE__,__FUNCTION__); \
	printf(__VA_ARGS__); \
}while(0)

#define log_error(...) do{ \
	printf("[Error]  (%s) (%s) : ",__FILE__,__FUNCTION__); \
	printf(__VA_ARGS__); \
}while(0)

#define log_printf(...) do{ \
	printf(__VA_ARGS__); \
}while(0)

#endif