# sudo vim /etc/default/grub
# isolcpus=0
sudo sed -i 's/GRUB_CMDLINE_LINUX_DEFAULT="\(.*\)"/GRUB_CMDLINE_LINUX_DEFAULT="\1 default_hugepagesz=1G hugepagesz=1G hugepages=2 iommu=on"/' /etc/default/grub
sudo ~/lib/dpdk-25.11/usertools/dpdk-hugepages.py --setup 2G