from scapy.all import *

iface = "eth0"
dst_mac1 = "b4:96:91:15:28:3"  # 目标MAC
# dst_mac2 = "b4:96:91:15:28:3"
src_mac = "66:77:88:99:aa:bb"  # 自定义源MAC

# 构造二层 + IP + UDP + 数据
pkt = Ether(dst=dst_mac1, src=src_mac)/\
      IP(src="192.168.1.100", dst="192.168.1.200")/\
      UDP(sport=1234, dport=5678)/\
      b"hello-dpdk-test"

sendp(pkt, iface=iface, loop=0, verbose=1)
