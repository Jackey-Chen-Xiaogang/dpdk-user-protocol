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

# -----------------------------------------------------------------------------
# 1. 三次握手（你原来的代码）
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
local_senq += 1

local_ack = syn_ack[TCP].seq + 1

tcp_ack = TCP(sport=SRC_PORT, dport=DST_PORT, flags="A", seq=local_senq, ack=local_ack)
ack_pkt = eth / ip / tcp_ack
sendp(ack_pkt, iface=IFACE, verbose=0)
print("\n✅ 三次握手完成")


print("\n========================================")
print("【阶段1】等待 DPDK 协议栈发送 FIN ...")

# 抓 DPDK 发来的 FIN
fin_pkt = sniff(iface=IFACE, filter=f"tcp src port {DST_PORT} and dst port {SRC_PORT} and (tcp[tcpflags] & tcp-fin) != 0", count=1, timeout=5)
if not fin_pkt:
    print("❌ 未收到协议栈 FIN，退出")
    exit(1)
local_ack += 1

print(f"✅ 收到协议栈 FIN：seq={local_senq}")

# 回复 ACK 确认 FIN
tcp_ack_fin = TCP(
    sport=SRC_PORT, dport=DST_PORT,
    flags="A",
    seq=local_senq,
    ack=local_ack  # FIN 占一个序号
)
ack_fin_pkt = eth / ip / tcp_ack_fin
sendp(ack_fin_pkt, iface=IFACE, verbose=0)
print(f"✅ 回复 ACK for FIN：ack={local_ack}")


print("\n========================================")
print("【阶段2】客户端发送 FIN，等待协议栈 ACK ...")

tcp_fin = TCP(
    sport=SRC_PORT, dport=DST_PORT,
    flags="FA",  # FIN+ACK
    seq=local_senq,
    ack=local_ack
)
fin_pkt_tx = eth / ip / tcp_fin
local_senq += 1  # FIN 占一个序号

ack_fin2 = srp1(fin_pkt_tx, iface=IFACE, timeout=2, verbose=0)
if not ack_fin2:
    print("❌ 未收到协议栈对 FIN 的 ACK")
else:
    print(f"✅ 收到协议栈 ACK：ack={ack_fin2[TCP].ack}")


# -----------------------------------------------------------------------------
# 4. 【关键测试】再发一次 FIN，测试 TIME_WAIT 状态是否正常
# -----------------------------------------------------------------------------
print("\n========================================")
print("【阶段3】强制再发一次 FIN，测试 TIME_WAIT 重复 FIN 处理")

tcp_fin_dup = TCP(
    sport=SRC_PORT, dport=DST_PORT,
    flags="FA",
    seq=local_senq - 1,  # 使用旧序号，模拟重复 FIN
    ack=local_ack
)
fin_dup_pkt = eth / ip / tcp_fin_dup
sendp(fin_dup_pkt, iface=IFACE, verbose=0)
print("✅ 重复 FIN 已发送，观察协议栈是否正常回复 ACK")

# 捕获协议栈回复的 ACK（TIME_WAIT 必须回复）
ack_dup = sniff(iface=IFACE, filter=f"tcp src port {DST_PORT} and dst port {SRC_PORT}", count=1, timeout=3)
if ack_dup:
    print(f"✅ 收到协议栈 ACK for 重复FIN：TIME_WAIT 工作正常！")
else:
    print("❌ 未收到 ACK：TIME_WAIT 异常！")

print("\n🎉 全部测试完成！")
