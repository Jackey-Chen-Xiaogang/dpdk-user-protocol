sudo perf record -F 99 -g -p $(pidof main) -- sleep 120
sudo perf report --sort cpu,symbol --stdio  #查看在函数在cpu上面的分布