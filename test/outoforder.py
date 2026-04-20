from scapy.all import *
import random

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

print("="*50)
print("TCP 三次握手 + 发送乱序数据包")
print(f"目的IP: {DST_IP}, 目的端口: {DST_PORT}")
print("="*50)

# -----------------------------------------------------------------------------
# 1. 三次握手（不变）
# -----------------------------------------------------------------------------
ip = IP(src=SRC_IP, dst=DST_IP)
eth = Ether(src=SRC_MAC, dst=DST_MAC)
tcp_syn = TCP(sport=SRC_PORT, dport=DST_PORT, flags="S", seq=ISS)
syn_pkt = eth / ip / tcp_syn

print("\n[1] 发送 SYN")
syn_ack = srp1(syn_pkt, iface=IFACE, timeout=2, verbose=0)
if not syn_ack:
    print("超时未收到 SYN-ACK")
    exit(1)

server_seq = syn_ack[TCP].seq
client_ack = syn_ack[TCP].ack

tcp_ack = TCP(sport=SRC_PORT, dport=DST_PORT, flags="A", seq=client_ack, ack=server_seq+1)
ack_pkt = eth / ip / tcp_ack
sendp(ack_pkt, iface=IFACE, verbose=0)
print("\n✅ 三次握手完成")

# -----------------------------------------------------------------------------
# 2. 构造两个数据包
# -----------------------------------------------------------------------------
data1 = b"packet1"  # 序号小的包（应该先发）
data2 = b"packet2"  # 序号大的包（应该后发）

seq_base = client_ack  # 握手后客户端的起始 seq


pkt1 = eth / ip / TCP(
    sport=SRC_PORT, dport=DST_PORT,
    flags="PA", seq=seq_base, ack=server_seq+1
) / Raw(load=data1)


pkt2 = eth / ip / TCP(
    sport=SRC_PORT, dport=DST_PORT,
    flags="PA", seq=seq_base + len(data1), ack=server_seq+1
) / Raw(load=data2)


print("\n🚨 发送乱序包：先发包2，再发包1")
print(f"包2 seq: {pkt2[TCP].seq} (大)")
print(f"包1 seq: {pkt1[TCP].seq} (小)")

resp = srp1(pkt2, iface=IFACE, timeout=1, verbose=0)
if resp:
    print(f"收到响应: seq={resp[TCP].seq}, ack={resp[TCP].ack}")
else:
    print("包2未收到响应")

resp = srp1(pkt1, iface=IFACE, timeout=1, verbose=0)
if resp:
    print(f"收到响应: seq={resp[TCP].seq}, ack={resp[TCP].ack}")
else:
    print("包1未收到响应")

print("\n✅ 乱序包发送完成！")
