# -*- mode: ruby -*-
# vi: set ft=ruby :

# KernelPulse Vagrant VM Configuration
# Base Box: Ubuntu Noble 24.04 LTS (64-bit)

Vagrant.configure("2") do |config|
  config.vm.box = "bento/ubuntu-24.04"

  # Forward guest port 8000 (FastAPI / Dashboard) to host port 8080 (localhost only)
  config.vm.network "forwarded_port", guest: 8000, host: 8080, host_ip: "127.0.0.1"

  # Mount project root to /workspace
  config.vm.synced_folder ".", "/workspace"

  # Configurable Resource Profiles:
  # - compact:  1536 MiB RAM, 1 vCPU
  # - balanced: 2048 MiB RAM, 1 vCPU (Default)
  # - expanded: 3072 MiB RAM, 2 vCPUs
  profile = (ENV["KP_PROFILE"] || "balanced").downcase
  case profile
  when "compact"
    ram = 1536
    cpus = 1
  when "expanded"
    ram = 3072
    cpus = 2
  else
    ram = 2048
    cpus = 1
  end

  config.vm.provider "virtualbox" do |vb|
    vb.name = "kernelpulse-vm"
    vb.gui = false # Headless startup
    vb.memory = ram
    vb.cpus = cpus
    vb.customize ["modifyvm", :id, "--natdnshostresolver1", "on"]
    vb.customize ["modifyvm", :id, "--ioapic", "on"]
  end

  # Automated and idempotent provisioning
  config.vm.provision "shell", path: "scripts/provision.sh"
end
