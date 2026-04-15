sudo ip -n ns1 link set enp15s0f0 up
sudo ip -n ns2 link set enp15s0f1 up
sudo ip -n ns1 addr add 192.168.10.10/24 dev enp15s0f0
sudo ip -n ns2 addr add 192.168.10.11/24 dev enp15s0f1
sudo ip netns exec ns1 ping -I enp15s0f0 192.168.10.11