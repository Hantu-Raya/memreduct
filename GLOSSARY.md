# Mem Reduct++

The words this project uses for Windows memory, cleaning it, and shipping an unofficial fork of Mem Reduct.

## Memory

**Working set**: The memory of a process, or of Windows itself, that is in RAM right now. _Avoid_: RAM usage, process memory

**System file cache**: The **working set** Windows keeps for file data that is read or written through its cache. File data that has left it may still be in RAM on the **standby list**. _Avoid_: disk cache

**Modified file cache**: Data in the file cache that has been changed and not yet written to its volume. _Avoid_: write cache

**Standby list**: RAM holding contents that no **working set** is using and that need no writing to disk, so Windows can give it straight back to its owner or reuse it for something else. Windows counts it as available memory, but it is not **free memory**. _Avoid_: cached memory

**Standby list (without priority)**: The part of the **standby list** at priority 0, the lowest of Windows' eight page priorities, which is reused first. _Avoid_: low standby

**Modified list**: RAM that no **working set** is using but whose changed contents are not yet saved to a file or a **pagefile**. Windows cannot reuse it for anything else until it is written, after which it joins the **standby list**. _Avoid_: dirty pages

**Free memory**: RAM with no contents worth keeping: the pages Windows counts as free or zeroed. Unlike Windows' "available" memory, it does not include the **standby list**. _Avoid_: available memory

**Registry cache**: The registry data Windows keeps in RAM. _Avoid_: registry memory

**Memory combining**: Merging pieces of RAM with identical contents into one shared copy. _Avoid_: deduplication, compression

**Commit charge**: The memory Windows has promised to programs and to itself, which it must be able to back with RAM or a **pagefile**, whether or not it has been used; Task Manager calls it "Committed". _Avoid_: virtual memory

**Commit limit**: The most **commit charge** Windows can promise at the moment: about the size of RAM plus the current size of every **pagefile**, so it rises when a pagefile grows. _Avoid_: virtual memory size

**Pagefile**: A file on disk where Windows keeps memory that has no file of its own, such as a program's private memory, once it has moved it out of RAM. A PC can have more than one. _Avoid_: swap file, page file

## Cleaning

**Clean**: One run that releases memory in the chosen **cleaning areas**. _Avoid_: reduct, optimize, boost

**Cleaning area**: One kind of memory a **clean** can act on, such as working sets or the **standby list**. _Avoid_: region, mask

**Automatic clean**: A **clean** the app starts by itself, because memory use reached a threshold or an interval elapsed. A **smart standby purge** is not one. _Avoid_: auto reduct

**Working-set exclusion**: A program the user has listed so that a **clean** leaves its **working set** alone. _Avoid_: whitelist

**Smart standby purge**: Emptying the whole **standby list** without being asked, because it has reached a set size while **free memory** is below a set amount. _Avoid_: ISLC mode, auto purge

**Pagefile guard**: The rule that leaves the **modified list** unflushed during a **clean** while the pagefiles, taken together, are nearly full. _Avoid_: pagefile protection

**Wipe pagefile at shutdown**: The Windows setting that erases pagefile contents when the PC shuts down. _Avoid_: pagefile cleaning

**Pagefile reclaim**: Forcing Windows to give back **pagefile** space held for another program's memory, without that program freeing it. _Avoid_: pagefile cleaning, pagefile defrag

**Pagefile report**: A snapshot of pagefile use, **commit charge**, the part of the **modified list** waiting to be written to a pagefile, and the processes with the most committed private memory not in RAM. Its per-process figures are upper bounds on pagefile use, not pagefile contents. _Avoid_: pagefile log

## Fork

**Upstream**: henrypp's original Mem Reduct and **routine** projects. _Avoid_: origin, official version

**Fork**: This project's unofficial line of Mem Reduct and **routine**, kept apart from **upstream**. _Avoid_: mod, port

**routine**: The helper library Mem Reduct is built on. _Avoid_: SDK, framework

**Display name**: "Mem Reduct++", the name users see. _Avoid_: app name

**Storage name**: "Mem Reduct", the name under which settings and autorun are kept, the same as in **upstream**. _Avoid_: old name, legacy name

## Releases and updates

**Release exe**: The single program file published for each version, which both runs as the app and installs itself over an **installed copy**. _Avoid_: installer, setup

**Installed copy**: The app as it sits on a user's PC, from where it checks for updates. _Avoid_: client

**Self-update**: An **installed copy** downloading a newer **release exe** that then installs itself in its place. _Avoid_: auto-update

**Update manifest**: The published `VERSION` file that states the latest version, where to download it and what its hash is. _Avoid_: feed, version file

**Signing key**: The private key, kept by the maintainer offline and outside the repository, that signs the **update manifest**. _Avoid_: certificate

**Signed update**: An update accepted because the **update manifest** carries a valid signature from the **signing key** and the download matches the hash in it. It does not mean the program file is code-signed. _Avoid_: signed exe, Authenticode update
