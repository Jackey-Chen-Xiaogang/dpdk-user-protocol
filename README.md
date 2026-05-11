编译流程:  
将用户态协议栈的代码编译为libdpdk.so（静态链接dpdk库），然后将c_interface.cpp链接libdpdk.so之后编译为libmynet.so
