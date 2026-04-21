from scapy.all import *
import random
import time

# ===================== 你只需要改这里 =====================
DST_MAC = "08:00:27:a0:0e:30"   # DPDK 网卡 MAC
SRC_MAC = "0a:00:27:00:00:00"   # 本机发包 MAC
DST_IP = "192.168.56.101"      # DPDK 协议栈 IP
SRC_IP = "192.168.56.1"        # 发包端 IP
DST_PORT = 2000                 # DPDK 监听端口
SRC_PORT = random.randint(1024, 65535)
IFACE = "vboxnet0"
# ========================================================

ISS = 1  # 初始序列号

local_senq = ISS
local_ack = 0

print("="*50)
print("TCP 被动关闭 + TIME_WAIT 强制测试")
print(f"目的IP: {DST_IP}, 目的端口: {DST_PORT}")
print("="*50)

ip = IP(src=SRC_IP, dst=DST_IP)
eth = Ether(src=SRC_MAC, dst=DST_MAC)
tcp_syn = TCP(sport=SRC_PORT, dport=DST_PORT, flags="S", seq=ISS)
syn_pkt = eth / ip / tcp_syn

print("\n[1] 发送 SYN")
syn_ack = srp1(syn_pkt, iface=IFACE, timeout=2, verbose=0)
if not syn_ack:
    print("超时未收到 SYN-ACK")
    exit(1)
local_senq += 1

local_ack = syn_ack[TCP].seq + 1

tcp_ack = TCP(sport=SRC_PORT, dport=DST_PORT, flags="A", seq=local_senq, ack=local_ack, Window=0)
ack_pkt = eth / ip / tcp_ack
sendp(ack_pkt, iface=IFACE, verbose=0)
print("\n✅ 三次握手完成")

packets = b"abcde"

tcp_push = TCP(sport=SRC_PORT, dport=DST_PORT, flags="PA", seq=local_senq, ack=local_ack)
push_pkt = eth / ip / tcp_push / packets

print("\n[2] 发送带数据的 PUSH")
sendp(push_pkt, iface=IFACE, verbose=0)
local_senq += len(packets)
print("✅ 发送 PUSH 完成")

pkt = sniff(iface=IFACE, count=1, timeout=5)
if not pkt:
    print("❌ 超时未收到数据 ACK，退出")
    exit(1)

local_ack += len(packets)
print(f"✅ 收到数据 ACK：ack={local_ack}")

pkt = sniff(iface=IFACE, count=1, timeout=5)
if not pkt:
    print("❌ 超时未收到数据 ACK，退出")
    exit(1)

pkt = sniff(iface=IFACE, count=1, timeout=5)
if not pkt:
    print("❌ 超时未收到数据 ACK，退出")
    exit(1)

pkt = sniff(iface=IFACE, count=1, timeout=5)
if not pkt:
    print("❌ 超时未收到数据 ACK，退出")
    exit(1)
tcp_updatewindow = TCP(sport=SRC_PORT, dport=DST_PORT, flags="A", seq=local_senq, ack=local_ack, Window=65536)
updatewindow_pkt = eth / ip / tcp_updatewindow
sendp(updatewindow_pkt, iface=IFACE, verbose=0)
print("\n✅ 发送窗口更新 ACK")

pkt = sniff(iface=IFACE, count=1, timeout=5)
if not pkt:
    print("❌ 没有收到push，退出")
    exit(1)

print("\n0窗口定时器测试完成\n")