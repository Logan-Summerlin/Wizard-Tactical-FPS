# Hosting for 500 players in four regions

What to rent, what it costs and how to set it up: 200 players at once in North America (Chicago) and 100 each in
Europe, South America and East Asia. How one server is configured is in
[HOSTING.md](../tools/package/HOSTING.md); how players will find the matches is in the
[online play plan](online-play-plan.md).

**In short:** one small virtual server (VPS) per region, about **$81 a month** for all four. Start with Chicago alone
for $18. Prices are list prices of 1 January 2027; check them before ordering.

## 1. What a match needs

One process of `spellstrike_ds` is one match of ten players, so 200 players are 20 processes. Measured on a virtual
machine with a 2.3 GHz Xeon: every server on the same core, ten simulated clients each, 60 ms round trip, 1% loss, all
five maps.

| Matches on one core | Players | Share of the core | Average tick | Connections lost |
|---:|---:|---:|---|---:|
| 1 | 10 | 4% | 0.35 to 0.40 ms | 0 |
| 10 | 100 | 34% | 0.30 to 0.43 ms | 0 |
| 20 | 200 | 71% | 0.17 to 0.47 ms | 0 |

* **Memory:** 11 MB for each match, and 11 MB once for the program that all of them share.
* **Recording:** these runs recorded nothing. Since then recordings, and the server as a whole, became cheaper: 15
  recorded matches take about 30% less of a core than before
  ([server plan](server-density-plan.md#2-what-was-built)).
* **Mode:** these runs used the sandbox mode. Matches of Sunder, measured later with 40 players, took the same: 3% of
  the core each.
* **Traffic:** 15 kB/s to each player while everybody runs and casts, 10 on average over a whole match, counted on the
  wire: 64 packets a second, 63 bytes of each for headers and encryption. The sums below use the 15.
* **Two cores for Chicago:** with 20 matches on one core, single ticks took up to 48 ms. The second core is there for
  that.
* **Not measured:** real players, a rented machine, the public internet, runs longer than a minute.

## 2. What to rent

[Vultr](https://api.vultr.com/v2/plans?per_page=500), plan *High Performance AMD*: 2 shared vCPUs, 2 GB RAM, 4 TB
traffic. One provider with the same plan everywhere means one way to set it up.

| Region | Players | Location | Matches | A month |
|---|---:|---|---:|---:|
| North America | 200 | Chicago | 20 | $18 |
| Europe | 100 | Frankfurt | 10 | $18 |
| South America | 100 | São Paulo | 10 | $27 |
| East Asia | 100 | Tokyo | 10 | $18 |
| **Total** | **500** | | **50** | **$81** |

What can be added:

| | A month | When |
|---|---:|---|
| [DDoS protection](https://docs.vultr.com/support/platform/billing/how-much-does-ddos-protection-cost) | $10 per server | once the addresses are public |
| Two dedicated vCPUs in Chicago | $40 instead of $18 | when ticks over 2 ms show up in the log: on shared vCPUs other customers can slow a match |
| [Traffic](https://docs.vultr.com/support/platform/billing/what-is-the-bandwidth-overage-rate) beyond the plans | $0.01 per GB | the plans and 2 TB free make 18 TB, enough for 450 players day and night. All 500 would use 19.7 TB (500 × 15 kB/s × 730 h), about $17 more. One further $6 server brings 2 TB |

Alternatives:

* **Europe for $10:** [OVH](https://us.ovhcloud.com/vps/) has 4 vCores, 8 GB and unlimited traffic in Germany. It
  offered no VPS in Chicago when this was written.
* **Seoul instead of Tokyo** costs the same. Tokyo is about
  [32 ms from Taipei and 45 ms from Hong Kong](https://hatsnet.io/docs/network/latency). Take Seoul if most players are
  Korean. Expect connections from mainland China to be unreliable with either.
* **Santiago instead of São Paulo** is $18, but farther from Brazil.

**Smaller machines:** the plan with one shared vCPU and 1 GB RAM for $6 should carry 15 matches
([server plan](server-density-plan.md)), a third of the price for a match. Nobody has measured one yet.

The game is made for a ping below 60 ms and playable up to 200 ([netcode](netcode.md#4-high-latency)). One location
serves a continent within that, not every player below 60 ms.

## 3. Setting up a region

Do Chicago first, play on it, then repeat these steps elsewhere. All commands run on an Ubuntu 24.04 VPS.

1. **Make a package.** Push an `mvp-*` tag, or run the *release* workflow by hand on GitHub and download the Linux
   package from the run. There is no playtest release yet. Servers and players need the same build.

2. **Install it** in `/opt/spellstrike`, so that `/opt/spellstrike/spellstrike_ds` exists:

   ```bash
   sudo mkdir -p /opt/spellstrike /etc/spellstrike
   sudo tar -xzf <package>-linux-x64.tar.gz -C /opt/spellstrike --strip-components=1
   sudo useradd --system spellstrike
   ```

3. **Open the ports.** Allow the same range in the provider's firewall if you use it.

   ```bash
   sudo ufw allow OpenSSH
   sudo ufw allow 27501:27520/udp
   sudo ufw enable
   ```

4. **Write `/etc/spellstrike/public.cfg`.** Bots fill empty places and make room for people.

   ```text
   hostname "Chicago"
   sv_maxplayers 10
   sv_maxclients 10
   mp_mode sunder
   mp_team_size 5
   mp_bots 1
   mp_warmup_time 30
   sv_hibernate 60
   sv_autorecord 5
   sv_conduct_kick 0
   sv_mapcycle "ashford_keep mirewood_abbey emberforge frostmere_harbor velthar_spire"
   map ashford_keep
   ```

   `sv_conduct_kick 0` only logs players whose aim looks like a program's. Keep it until the limits have been compared
   with real players ([fair play](fair-play.md#3-who-aims-like-a-machine)).

5. **Write `/etc/systemd/system/spellstrike@.service`.** The part after the `@` is the port.

   ```ini
   [Unit]
   Description=Spellstrike match on UDP port %i
   Wants=network-online.target
   After=network-online.target

   [Service]
   User=spellstrike
   WorkingDirectory=/opt/spellstrike
   StateDirectory=spellstrike/%i
   UMask=0077
   ExecStartPre=/usr/bin/cp /etc/spellstrike/public.cfg /var/lib/spellstrike/%i/
   ExecStart=/opt/spellstrike/spellstrike_ds -userdir /var/lib/spellstrike/%i -port %i -stats 60 +exec public.cfg
   Restart=on-failure
   RestartSec=5
   NoNewPrivileges=yes

   [Install]
   WantedBy=multi-user.target
   ```

6. **Start the matches,** 20 in Chicago and 10 elsewhere (`{27501..27510}`):

   ```bash
   sudo systemctl daemon-reload
   sudo systemctl enable --now spellstrike@{27501..27520}
   ```

7. **Watch the machine.** Write `/etc/systemd/system/spellstrike-watch.service`, then
   `sudo systemctl enable --now spellstrike-watch`:

   ```ini
   [Unit]
   Description=Alarms of the Spellstrike servers

   [Service]
   DynamicUser=yes
   SupplementaryGroups=systemd-journal
   ExecStart=/usr/bin/python3 /opt/spellstrike/server_watch.py --day-gb 100
   Restart=on-failure

   [Install]
   WantedBy=multi-user.target
   ```

   It writes an `ALARM:` line when the processor is above 80%, or `steal` above 5%, for ten minutes, when a server skips
   ticks, and when the machine has sent more than `--day-gb` in 24 hours. To get the alarms somewhere, add
   `--notify "<command>"`: it is run with the text as its last argument, for example a script that posts to your
   Discord. The watch stops nothing.

8. **A machine with 1 GB** also gets 1 GB of swap. It stays empty; it is there so that no match is killed if the memory
   ever runs out. For the same reason the units have no `MemoryMax`.

   ```bash
   sudo fallocate -l 1G /swapfile
   sudo chmod 600 /swapfile
   sudo mkswap /swapfile
   sudo swapon /swapfile
   echo '/swapfile none swap sw 0 0' | sudo tee -a /etc/fstab
   ```

9. **Add a DNS name** for each region. Players enter `chi.example.com:27501` under **Play Online**.

10. **Check it** from your own computer with the load tester in the package:
    `./spike_netsim --connect chi.example.com:27501 --map ashford_keep --clients 2 --lag 0 --loss 0`.

The settings of step 4 and the check of step 10 were run on a development machine, and systemd accepts the files of
steps 5 and 7. The steps as a whole have not been run on a rented server.

## 4. Running it

| Task | How |
|---|---|
| Is a match healthy? | `journalctl -u spellstrike@27501`; the `ds: stats:` lines have `p99_ms`, `over2ms` and `skips`. Rising `skips` mean the machine is too slow |
| Is the machine healthy? | `journalctl -u spellstrike-watch`, and `steal` in `vmstat 5`: what other customers take |
| Change the settings | edit `public.cfg`, then `sudo systemctl restart 'spellstrike@*'`; this ends running matches |
| Update the game | stop all matches, replace `/opt/spellstrike`, start them, and give players the same build: another build is refused |
| A disputed match | the last five of each server are in `/var/lib/spellstrike/<port>/demos`; they contain player names |
| More matches | open more ports and start more instances, as long as the CPU is below about 70%. `tools/ci/server_farm.py` measures what a machine carries ([testing](testing.md#4-bots-network-memory-endurance)) |

## 5. What is missing

Players cannot see which matches exist or have room; they have to be given addresses. That works for a group on
Discord, not for strangers. The [online play plan](online-play-plan.md) closes the gap with no further machine.
