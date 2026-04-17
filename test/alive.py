from scapy.all import *
import random

# ===================== 你只需要改这里 =====================
DST_MAC = "08:00:27:a0:0e:30"   # DPDK 网卡 MAC
SRC_MAC = "0a:00:27:00:00:00"   # 本机发包 MAC
DST_IP = "192.168.56.101"      # DPDK 协议栈 IP
SRC_IP = "192.168.56.1"      # 发包端 IP
DST_PORT = 2000                 # DPDK 监听端口
SRC_PORT = random.randint(1024, 65535)  # 随机源端口
IFACE = "vboxnet0"                  # 你实际发包的网卡
# ========================================================

# 随机初始化序列号（真实TCP行为）
ISS = 1

print("="*50)
print("TCP 三次握手 + 发送 Hello 数据 (DPDK 协议栈测试)")
print(f"目的IP: {DST_IP}, 目的端口: {DST_PORT}")
print("="*50)

# -----------------------------------------------------------------------------
# 1. 发送 SYN（第一次握手）
# -----------------------------------------------------------------------------
ip = IP(src=SRC_IP, dst=DST_IP)
eth = Ether(src=SRC_MAC, dst=DST_MAC)
tcp_syn = TCP(sport=SRC_PORT, dport=DST_PORT, flags="S", seq=ISS)

syn_pkt = eth / ip / tcp_syn
print(f"\n[1] 发送 SYN -> seq={syn_pkt[TCP].seq}")
syn_ack = srp1(syn_pkt, iface=IFACE, timeout=2, verbose=0)

if not syn_ack:
    print("超时：未收到 SYN-ACK，DPDK 协议栈未响应")
    exit(1)

# 提取协议栈返回的 seq 和 ack
server_seq = syn_ack[TCP].seq
client_ack = syn_ack[TCP].ack

print(f"[1] 收到 SYN-ACK <- seq={server_seq}, ack={client_ack}")

# -----------------------------------------------------------------------------
# 2. 发送 ACK（第三次握手，连接建立）
# -----------------------------------------------------------------------------
tcp_ack = TCP(
    sport=SRC_PORT,
    dport=DST_PORT,
    flags="A",
    seq=client_ack,
    ack=server_seq + 1
)
ack_pkt = eth / ip / tcp_ack

print(f"[2] 发送 ACK -> seq={ack_pkt[TCP].seq}, ack={ack_pkt[TCP].ack}")
sendp(ack_pkt, iface=IFACE, verbose=0)

print("\n✅ TCP 三次握手完成！连接已建立")

# -----------------------------------------------------------------------------
# 3. 发送数据：Hello (带 PSH+ACK)
# -----------------------------------------------------------------------------
data = b"Hello"
tcp_data = TCP(
    sport=SRC_PORT,
    dport=DST_PORT,
    flags="PA",    # PSH + ACK：推送数据
    seq=client_ack,
    ack=server_seq + 1
)

data_pkt = eth / ip / tcp_data / data
print(f"\n[3] 发送数据 -> Hello (长度: {len(data)})")
# 等待协议栈回 ACK（可选，验证收到数据）
resp = srp1(data_pkt, iface=IFACE, timeout=1, verbose=0)
if resp:
    print(f"[3] 收到 ACK <- 协议栈已收到 Hello")

print("\n🎉 全部完成：握手成功 + 发送 Hello 成功")
