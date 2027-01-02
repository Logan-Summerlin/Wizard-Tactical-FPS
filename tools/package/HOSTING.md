# Host a Spellstrike match

Use the same build on the server and every client. For two friends and eight bots, start with a Linux VM with 2 vCPUs and 2 GB RAM in a region between the players. Extract the Linux package and run from its SPELLSTRIKE folder as an unprivileged user. For source builds, use the linux-server preset and compile content as described in BUILDING.md. Supply the compiled base directory with `-basedir`.

## First game

1. Create a private directory for the host. Run `install -d -m 700 "$HOME/coop"` and `install -m 600 base/coop.cfg "$HOME/coop/coop.cfg"`.
2. Edit the private copy. Replace **choose-something** with a unique random password of 20–27 alphanumeric characters. Leave remote administration disabled unless needed. Keep private configs out of packages and source control.
3. Run `./spellstrike_ds -userdir "$HOME/coop" +exec coop.cfg`. The user directory overrides the shipped example. Use `tmux new -s coop` first to keep stdin available over SSH. Type `status` to check players and `quit` to stop.
4. Allow UDP 27500 in the cloud security group and host firewall. For example, use `sudo ufw allow 27500/udp` on a host already using UFW. Restrict source IPs to the players where practical. Point an A record at the public IPv4 address.
5. Each player chooses **Play Online**, enters the host and password, picks the same side or Auto, and selects **Connect**. In warmup use the console to type `ready`. The sample starts after 120 seconds even without ready-up. Restart the map from the server if the match started before everyone arrived.

| Network | Cloud | Home |
|---|---|---|
| GNS (default) | Public IP and UDP rule, no VPN required | Forward UDP 27500 to the host's reserved LAN address and use dynamic DNS if needed |
| ENet (development) | Use a private network or VPN. Passwords are plaintext | Trusted LAN only |
| No inbound port | Use a reachable host or VPN | With carrier-grade NAT, use a cloud host or VPN |

GNS encrypts traffic and challenges the source address. It does not verify the host's identity. Exchange the address privately and use a unique password. Never publish the sample password as a live credential. For remote administration set a different `rcon_password` in the private config and in the connected client's console. Use `rcon status`, `rcon map_restart`, `rcon bot_difficulty 2` or `rcon kick <number>`. Anyone with this password and access to the match has server console privileges.

## systemd

Install the package at /opt/spellstrike, create an unprivileged spellstrike account, and put its private coop.cfg in /var/lib/spellstrike with owner spellstrike and mode 600. Save the following as /etc/systemd/system/spellstrike.service.

```ini
[Unit]
Description=Spellstrike dedicated server
After=network-online.target

[Service]
User=spellstrike
WorkingDirectory=/opt/spellstrike
StateDirectory=spellstrike
UMask=0077
ExecStart=/opt/spellstrike/spellstrike_ds -userdir /var/lib/spellstrike -log /var/lib/spellstrike/server.log -stats 60 +exec coop.cfg
Restart=on-failure
RestartSec=5
NoNewPrivileges=yes

[Install]
WantedBy=multi-user.target
```

Run `sudo systemctl daemon-reload` and `sudo systemctl enable --now spellstrike`. Check `journalctl -u spellstrike`. To update, stop the service, replace the binaries and base folder together, retain the private config, restart the service and distribute the matching client build. A build mismatch names both versions. A timeout can also mean different transports, a closed UDP rule or a stale DNS record.

## Running for days

| Setting (coop.cfg) | Meaning |
|---|---|
| `sv_mapcycle "ashford_keep mirewood_abbey"` | the maps after one another, one match each; empty: the same map again |
| `sv_hibernate 60` | the world stands still after 60 s without a player, and goes on when one connects; 0: never |
| `sv_autorecord 5` | records every match to `demos/auto_<date>_<map>.gdem` in the user directory and keeps the last five, about 1 MB per minute with ten players |

The Linux package has `server_watch.py`, which tells when a machine gets too slow or sends too much: `python3 server_watch.py --notify <command>` runs the command with the text of each alarm. It reads the log of systemd units named `spellstrike@<port>`.

A `map` command with a name that does not exist leaves the running match alone. A server that cannot start its first map exits with an error, so systemd restarts it and `journalctl` shows why.

## Fair matches

The server decides every hit and sends each player only what they may know, so the defaults need no change: leave `sv_seed 0` (a new secret seed for every match; a fixed one lets a modified client compute the spread), `sv_occlusion 1` and `sv_cheats 0`, and use GNS. `net_clients` shows what the server had to correct or refuse for each client.

The game is made for a ping below 60 ms and can be played up to 200. A shot counts where the shooter saw the target, but never by a picture older than `sv_maxunlag 0.2` seconds, and a target who has reached cover can be hit for `sv_maxunlag_cover 0.1` seconds at most, so a high ping gains nothing around corners. From a ping of about 150 ms on, shots at moving targets begin to miss; `sv_maxunlag 0.25` helps those players, at the cost of everyone they shoot at in the open.

A player whose aim looks like a program's in two ways is kicked with the text "suspected cheating"; the log has the reason. They can connect again, so set a new `sv_password` to keep somebody out. The limits come from simulated players: play a few matches with `sv_conduct_kick 0` first, which only writes the log, and look at the counts of players you trust with `conduct`. If a kick is disputed, a recording (`sv_autorecord`) shows it: `demo_verify auto_<date>_<map>` prints the counts and `playdemo` in a client of the same build plays the match.

**After a crash** keep these files: the log named by `-log` (its end has the call stack; the next start renames it to `<log>.prev`, the one after that replaces it), and from the user directory the newest `demos/auto_*.gdem`. The demo holds every input of the match up to the last second, so a developer can play the crash again. It contains the players' names.
