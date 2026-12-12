# LAN setup

The default DNS listener uses TCP and UDP port `53`; NAS uses TCP port `80`.
These ports may require permission to bind privileged ports. On Linux, check the
first unprivileged port in the server's network namespace with:

```sh
sysctl net.ipv4.ip_unprivileged_port_start
```

For a native build, an administrator can grant the executable permission to
bind privileged ports without running the server as root:

```sh
sudo setcap cap_net_bind_service=+ep ./build/mkwii-server
```

Only grant this capability to a trusted binary. Rebuilding may remove it.
The Docker image already grants the capability to its server executable, but
publishing low host ports may still depend on the Docker host's permissions.

If startup reports `could not bind`, check for existing listeners:

```sh
ss -ltnp
ss -lunp
```

Check both TCP and UDP for DNS. Process details may require additional
permissions. Port overrides in `.env` can help with local smoke tests, but
clients may expect the default ports.

No router port forwarding is required for LAN testing. Allow the necessary
traffic through the host firewall and use a LAN-reachable IPv4 address. KiWii
binds its listeners on all interfaces; restrict access as needed. Its DNS
service does not forward unrelated queries, so do not use it as a shared
general-purpose resolver.
