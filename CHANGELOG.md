# Change Log

## [2.6.0] - 2026-12-25
Changes since 2.5.3: a review of the whole application for hidden bugs, with most of the work on mounts and serves, and a few features taken from other forks.

Mounts:

-   NEW: a mount is shown as "Mounting" until its folder really is mounted (Linux; it said "Mounted" as soon as rclone started). The post-mount script waits for it, 60 seconds at most: it used to run while the folder was still empty
-   NEW: a mount whose rclone ends by itself (killed, crashed) is mounted again after 5, 15 and 45 seconds, at most three times in ten minutes; the dead mount it leaves in the folder ("Transport endpoint is not connected") is removed first (idea from the RcloneBrowserNG fork). An ended mount also has a button that mounts it again
-   NEW: files the VFS cache has not uploaded yet are shown in the row of the mount or serve, and Unmount, Stop and Quit warn about them (idea from the RcloneBrowserNG fork)
-   NEW: "Force unmount", offered after an unmount that failed because the mount is in use; the reason fusermount gives is shown in the output of the mount
-   CHANGED: the options of a mount win over the "Default mount options" of the Preferences. The defaults came last, so their `--vfs-cache-mode writes` replaced the cache mode chosen in the Mount dialog
-   CHANGED: a new mount has the remote control on ("0", a free port), which "Refresh cache" and the pending uploads need; empty the field to turn it off
-   FIXED: a mount with `--log-file` or a quiet `--log-level` in its options never ran its post-mount script, had no "Refresh cache", and could not be unmounted on Windows
-   FIXED: `~/folder` as a mount point made a folder named "~", and spaces around the mount point were kept; a missing mount folder can be created from the dialog
-   FIXED: mounts started with the application failed when the configuration has a password: they now wait until it was entered

Serves:

-   NEW: Serve: "VFS cache max size" for webdav-webui, whose `full` cache could fill the disk
-   NEW: Serve: the dialog remembers the last type, address, user and "read only" (with "remember last options" on), never the password
-   NEW: when the rclone backend crashes it is started again, at most three times in ten minutes, and the serves which ran are started again with it; the same after the rclone or configuration path was changed in the Preferences, which ended every serve silently
-   FIXED: Serve: with `--cert` and `--key` or `--baseurl` in the extra options, the address to open and copy was wrong (always `http://`, no base URL)
-   FIXED: Serve: with a backend that had failed to start, Serve and Restart only showed a message until the next start of the application: they start the backend now. A slow start gets 30 seconds instead of 10
-   FIXED: Serve: stopping or starting a serve could time out while large folders were being listed
-   FIXED: Serve: the dialog cut the note under the cache mode of webdav-webui, and with "Advanced" open it needed a screen of more than 900 pixels to reach its buttons: it grows as far as the screen allows, then the fields scroll
-   CHANGED: Serve: an idle serve no longer writes the same statistics line every 5 seconds, which pushed the useful lines out of its output

Quitting and transfers:

-   FIXED: Quit in the tray menu did not wait for the mounts to be unmounted: it killed rclone, and a dead mount could stay in the folder. All ways to quit now do the same, and closing the window twice no longer asks twice
-   FIXED: when a mount could not be unmounted and Quit was given up, the serves were shown as ended while they still ran
-   CHANGED: stopping a transfer lets rclone end by itself for up to 3 seconds (Linux, macOS, BSD), so it removes its partial files and the lock of a bisync; it was killed at once
-   NEW: the computer does not go to sleep while transfers run on Linux too (through systemd), as on Windows and macOS (idea from the RcloneExplorer fork)
-   NEW: the ETA of a job also shows the time of the end (idea from the RcloneBrowserNG fork)

Remotes, tasks and performance:

-   FIXED: Rclone Browser could crash when a window was closed while its rclone still ran: a remote tab closed right after it was opened (since 2.5.0), the Preferences during "Test", the Delete window, a mount during its post-mount script
-   FIXED: Google Drive: with two tabs in different modes (own files, shared with me, trash), opening a folder in one tab used the mode of the other; a file dropped on a tab always used "own files"
-   FIXED: large remotes with preemptive loading on made the window freeze: its lists of folders were searched from the start for every folder
-   FIXED: with two schedules for the same task, the list of tasks could lose another task from view
-   FIXED: jobs with the same status changed places every time the Jobs tab was sorted
-   FIXED: with white icons the texts of the scheduler were black on dark
-   FIXED: a warning tells when the tasks could not be saved (disk full, read-only folder); nobody was told
-   FIXED: Export tells when the list could not be written completely (disk full)
-   FIXED: spaces around the rclone and configuration paths in the Preferences are ignored, as "Test" already did; "Restore Defaults" of a transfer also clears the filter rules
-   FIXED: the output of a mount or stream is limited to its last 10000 lines (a verbose mount used more and more memory); the job log keeps everything
-   CHANGED: the update check uses HTTP/1.1
-   CHANGED: CI runs the end-to-end tests with rclone 1.76.1; `scripts/dev.sh fuse` runs the mount tests with real FUSE mounts

## [2.5.3] - 2026-12-11
Changes since 2.5.2: quicker seeking in videos served by webdav-webui.

-   CHANGE: Serve: "VFS cache mode" of a new webdav-webui serve starts at `full` instead of `off`: seeking in a video served from a network remote no longer reads from the remote for every step of the player (measured with a remote answering in 700 ms: 0.5 s instead of 1.8 s for a seek ahead, 0.2 s instead of 3.0 s for three steps back). The mode saved by an earlier version is kept. `full` uses disk space in rclone's cache folder
-   NEW: Serve: "Player max retries" of webdav-webui goes down to "unlimited" (`--webui-player-max-retry -1`)

## [2.5.2] - 2026-12-09
Changes since 2.5.1: options for serves, as mounts have them.

-   NEW: Preferences: "Default serve options" in the General tab, default `--stats 5s --stats-one-line --log-level INFO`, used by every serve
-   NEW: Serve: the Serve dialog has an "Extra options" tab with the default serve options and this serve's own, written as for `rclone serve <type>`. Serves run inside the backend, so the serve type's, VFS, proxy, filter and global options become parameters of `serve/start` (rclone rejects the ones the type does not know); `--log-level`, `-v`, `-vv`, `-q` and the `--stats` options act on the serve's output in the Jobs tab (the backend logs at DEBUG while a serve asks for it, and its stats count the traffic of every serve); the backend's own logging options are not used. The address, user, password and credentials (`--auth-key`, `--webui-secret`) are refused. The serve's details show its options, and Restart reuses them. The rc server's lines, which at DEBUG hold the parameters of every rc call and so the serves' passwords, never reach a serve's output

## [2.5.1] - 2026-12-09
Changes since 2.5.0: the serves in the Jobs tab show their log.

-   NEW: Serve: the row of a serve in the Jobs tab has "Show Output", as a mount has: the serve's lines of the backend's log (its start, the requests, FTP commands and SSH logins, its errors) and Rclone Browser's own lines (start, stop, end), password masked. The backend now logs at INFO level (`rclone rcd -v`) so that the requests appear. With two serves of the same type, their requests show in both rows: the backend's log does not say which serve a request went to
-   NEW: Serve: the Started/Finished line of a serve is coloured like the other jobs
-   CHANGED: CI: a release is published without waiting for the macOS build, which often gets no macOS arm64 runner for a long time; its DMG is attached when that job succeeds (a re-run of the failed job does it), and `scripts/attach-macos-dmg.sh` re-runs it until the DMG is attached

## [2.5.0] - 2026-12-08
Changes since 2.4.1: features taken from other forks of Rclone Browser (rewritten for this code base), bug fixes from a new bug-hunting review, and Qt 6.12.1 for the release builds. The macOS build now needs macOS 14.4 or newer (13.0 before), the minimum of Qt 6.12.

-   NEW: credentials are masked (`***`) in the output of transfers, mounts, streams and the progress and Delete windows: with `-vv` rclone prints the values it takes from the environment, such as the rc password of a mount or the secret key of an S3 remote set through `RCLONE_CONFIG_*` variables (idea from the totza2010 fork)
-   NEW: Preferences, Misc, "Job logs": every transfer and mount can write its output to a file of its own in the `logs` folder of the configuration folder, credentials masked, with the command at the top and the result at the end; logs older than a number of days (30 by default) are deleted at start, and "Open folder" shows them. Off by default; a transfer with `--log-file` keeps writing to that file (idea from the totza2010 fork)
-   NEW: the Started/Finished line of a job, mount or stream shows the finish time in green, or in red after an error (from the Nicolaius fork)
-   NEW: the window title shows the version ("Rclone Browser 2.5.0") instead of "BETA release" (from the Nicolaius fork)
-   NEW: a remote tab shows a "Tier" column (the storage class: S3 STANDARD or GLACIER, Azure Hot or Archive, ...) as soon as a listed file has one; other remotes do not show it (idea from the xrp001 fork)
-   NEW: a remote tab asks rclone what its backend can do, and turns off Public link, About and Cleanup where the backend has not got them (with a tooltip saying so); Dedupe is offered in the Tools and right-click menus for every backend that can hold duplicate names, not only Google Drive (idea from the totza2010 fork)
-   NEW: Linux ARM64 (aarch64) AppImage, built on Ubuntu 24.04, so it needs glibc 2.39 or newer (from the Nicolaius fork)
-   FIXED: a remote tab with preemptive loading on could crash when a refresh, Delete or Rename removed folders that were still waiting to be preloaded
-   FIXED: Stream: rclone's errors (a file not found, a wrong remote) were never shown, as rclone was started with no way to read its output
-   FIXED: the Public link, Tree, Size, About, Check, Dedupe and Export windows, with their rclone process, stayed in memory after they were closed; closing one while rclone still runs now stops rclone instead of leaving it running
-   FIXED: Create folder, Rename, Copy, Move and Delete in a remote tab could use a row that a listing finishing at the same time had moved or removed; Delete of several items now refreshes every folder they were in, not only the last one, and a Move whose folder was gone in the meantime could freeze Rclone Browser
-   FIXED: the file dialog crashed at its first opening when the system reported no Documents, Downloads, Desktop, Pictures, Movies or Music folder
-   CHANGED: macOS: the release needs macOS 14.4 or newer (2.4.1 ran on 13.0), as Qt 6.12 does
-   CHANGED: the release builds use Qt 6.12.1 (was 6.10.3), installed with aqtinstall from its development branch (3.3.0, the last release, cannot install Qt 6.11 or later); building with Qt 6.12 needs CMake 3.25 or newer, and the Linux build needs `libva2` and `libva-drm2`
-   CHANGED: CI runs the end-to-end tests with rclone 1.76.0; `scripts/dev.sh` has a `qt612` flavor (Ubuntu 22.04 with Qt 6.12.1, as in CI)
-   CHANGED: tests: new unit tests of the output masking, the job logs, the backend features and the progress window, and end-to-end tests of Stream and of preemptive loading over removed folders

## [2.4.1] - 2026-11-18
The first release of the 2.4.0 changes below: the CI run of the v2.4.0 tag failed in tests added in 2.4.0, so 2.4.0 has no release. No program code changed since 2.4.0; only those tests did (they now pass on Windows and OpenBSD, and with the rclone 1.75.2 of the CI).

## [2.4.0] - 2026-11-18
Changes since 2.3.0: bug fixes from a full bug-hunting review of the Linux build. On S3, Google Cloud Storage and Azure Blob remotes, Create folder, Delete, Rename and the transfers that create or remove empty folders now pass rclone's directory marker options (`--s3-directory-markers`, `--gcs-directory-markers`, `--azureblob-directory-markers`), so an empty folder there is kept as a `name/` marker object; with `--create-empty-src-dirs` this costs one more request for every file uploaded to such a remote.

-   FIXED: a folder made with Create folder on an S3, Google Cloud Storage or Azure Blob remote did not appear, because rclone creates nothing there for an empty folder; it is now kept as a directory marker
-   FIXED: on those remotes Delete of an empty folder left its marker behind, Rename of a folder left its empty subfolders (and an empty folder itself) behind, and a folder Move or a transfer with `--create-empty-src-dirs` or `--delete-empty-src-dirs` did not create or remove the empty folders
-   FIXED: after Rename of a folder the files and folders listed below it kept the old path, so an action on one of them failed until the next refresh; a new name with `/` is refused, and an unchanged name does nothing
-   FIXED: a bucket that holds both an object `a` and a folder `a/` showed them as one row
-   FIXED: a refresh that removed a folder still being listed, or a file still waiting for its icon, could crash Rclone Browser
-   FIXED: an rclone that cannot be started (missing or not executable) left a transfer job "Running", a mount "Mounted", a stream "Streaming", or a progress or Delete dialog open with no way to close it; each now ends with the error shown
-   FIXED: Delete: Cancel while the remaining deletions waited for a free slot left the dialog "Cancelling" for good
-   FIXED: Refresh of the Remotes list while the previous listing still ran showed every remote twice, and an rclone that crashed during the listing was reported as one that cannot be started
-   FIXED: the Filter tab of a task and the filter of the folder Move/Copy dialog passed blank lines and `#` or `;` comment lines as rules, and rclone stopped with "malformed rule"; they are skipped, as in a filter file
-   FIXED: Stream: a file name with spaces reached the player as several arguments; an empty player command, or a player that cannot be started, now shows an error and stops rclone
-   FIXED: Export: a name with a double quote broke its CSV line, and extra options with quotes or a double space were passed wrongly
-   FIXED: the upload file dialog crashed with a translated Qt (it looked for a button named "Open")
-   FIXED: Check: "Download" and "Size only" could both be checked, although they exclude each other
-   FIXED: queue: deleting a task that waited in the queue skipped the next queued item, kept the deleted task when it waited first while another transfer ran, and put the count of the Queue tab out of step; a saved transfer added to an empty queue ran as a scheduled task instead of a queue task
-   FIXED: scheduler: a cron field that starts with a comma (`,5`) or puts a value next to a star (`1*`, `*5`) is reported as not valid instead of being accepted, and a cut-short line of `scheduler.conf` is skipped instead of being read past its end
-   FIXED: "Add to scheduler" with mount tasks said that they cannot be added to the queue
-   FIXED: a mount script that returns 0 showed "Finished (returned error code: 0)" with one of the icon themes
-   FIXED: "rclone config" did nothing when the terminal could not be started; it now shows an error
-   FIXED: Linux: without `XDG_CONFIG_HOME` (or with a relative one) a portable `rclone-browser.ini` was looked for in `/rclone-browser`
-   FIXED: Linux: the message about missing write access to the temporary folder cut the end of the folder's name
-   FIXED: memory leaks: queue and task list items, deleted tasks, the unsaved tasks of the Transfer and Mount dialogs, mount scripts, the cron parser, and an error box on every failed quit
-   CHANGED: tests: new end-to-end tests of Delete, mounts and the Remotes list, and unit tests of the file and mount dialogs; like the others they use local throwaway configs only

## [2.3.0] - 2026-11-07
Changes since 2.2.0: bug fixes of the scheduler, of the tasks file and of Unmount on Linux, found in a review with rclone 1.76.0. A cron list with a range or a step (`30,1-10/2`, `1,*/20`) now runs at the times it names, so a schedule saved with one runs at other times than before.

-   FIXED: scheduler: a cron step of 0 (`*/0` in the minutes or hours) crashed Rclone Browser, and a step with nothing to step through (`/5`) or an empty list element (`1,,2`) crashed it too; they are now reported as not valid
-   FIXED: scheduler: Validate or Save of a cron definition that matches no date (`0 0 30 2 *`, `0 0 31 4 *`, `1/5 * * * *`) froze Rclone Browser; such a definition is now reported as not valid ("It matches no date.")
-   FIXED: scheduler: in a cron list a range or step after a comma also kept its start as an item, so `30,1-10/2` ran at every minute from 1 to 10 and `1,*/20` ran every minute
-   FIXED: scheduler: a Debug build aborted on every cron definition (the parser read past the end of each field)
-   FIXED: a tasks file that could not be read in full (written by a newer Rclone Browser, or truncated) lost every task after the unreadable one at the next save, which replaced it; it is now kept as `tasks.bin.unreadable-<hash>` next to it first, and a truncated last task is no longer loaded with broken values
-   FIXED: scheduler: during the 59th minute of every hour the schedules were checked every second instead of once at the start of the next minute
-   FIXED: Linux: on a system with only fuse3 (no `fusermount`, only `fusermount3`) Unmount did nothing and the mount stayed "Unmounting" with its button disabled, and quitting with that mount waited forever; `fusermount3` is now used when `fusermount` is missing, and an unmount program that cannot be started is reported as a failed unmount

## [2.2.0] - 2026-10-23
The final release of everything in 2.1.0-beta.1 and 2.1.0-beta.2 below; there is no final 2.1.0, so these are the changes since 2.0.0. No program code changed since 2.1.0-beta.2; only the version number and the documentation did.

## [2.1.0-beta.2] - 2026-10-23
Changes since 2.1.0-beta.1.

-   NEW: running serves are listed in the Jobs tab like mounts: each row shows "Starting", "Serving", "Finished" or "Error" with the type and source folder, and has Copy URL, Open in browser (http, webdav and webdav-webui), Stop (then Close), Restart with the same settings and a details panel. Serves count in "Jobs (N)" and follow the Jobs filter, sort and Clean; Stop All does not stop them; a backend restart or stop marks them finished ("Backend stopped")
-   NEW: "webdav-webui" serve type, right after webdav in the Serve dialog: rclone's `serve webdav` with the web interface of the rclone webui fork (browse, upload, download, edit, delete and move, download and public links, media player), with all its options (Basic and Advanced), a VFS cache mode, and the last values remembered except the secret. It needs an rclone built from that fork; with another rclone the dialog says so and OK stays disabled, and with the fork the plain webdav type is served without the web interface
-   NEW: a "Serve" button in a remote tab's button row, next to Mount and Stream
-   FIXED: at small remote icon sizes (for example 1.0) the items of the Remotes list overlapped, so a remote could not be selected precisely; the list now sizes its items from the icon and the font for the tiles, list and long list layouts at every icon size
-   CHANGED: the "Serves" window and File > "Serves…" are removed; serves are in the Jobs tab
-   CHANGED: tests: `scripts/dev.sh` takes `RB_RCLONE_WEBUI=/path/to/rclone` (an rclone built from the webui fork) to run the webdav-webui end-to-end test; without it that test is not registered

## [2.1.0-beta.1] - 2026-10-22
Changes since 2.0.0. They include the fixes for two bugs of 2.0.0 that could delete data: Delete on a multi-selection that included a top-level row could purge that whole folder, and a folder Move with "Delete empty source directories" could remove an emptied Google Cloud Storage bucket (the first two FIXED lines).

-   NEW: "Bisync" mode in the Transfer dialog runs `rclone bisync` between two folders (Upload and Download, saved tasks, Dry run, queue and scheduler), with "First run / resync", conflict resolution (none, newer, older, larger, smaller, path1, path2), "Resilient", "Recover" and a "Workdir"; a Bisync task leaves out the six options that bisync rejects, ignores, turns into deletions or cannot stay in sync with - #243
-   NEW: "Copy to…" in a remote's right-click and Tools menus copies one file to a name and place you type, on the same remote, on another remote or to a local path (`rclone copyto`) - #192
-   NEW: "Upload from URL…" in the same menus uploads a file from an http or https address into the selected folder (`rclone copyurl`), named from the address or by you, with an option not to overwrite an existing file - #199
-   NEW: "Serve…" in a remote's right-click and Tools menus serves the selected folder (a top-level row of the tab included) over http, webdav, ftp, sftp, dlna, nfs, restic or s3 through the private backend (`rclone serve`), on 127.0.0.1 and read-only by default (restic has no read-only mode), and "Serves…" in the File menu opens a window that lists the running serves with Copy URL and Stop; serves are not saved and end when Rclone Browser quits - #129
-   NEW: the path field of a remote tab is editable: type a path and press Enter or "Go" to open it as a top-level row of the tab (the tab's own `remote:` prefix is accepted), Ctrl+L moves the cursor into the field and Esc puts back the selected path; an Internet Archive remote opens with the cursor in the field, ready for an item identifier, and a Google Drive tab drops the typed rows when its mode changes - #16, #148
-   NEW: a "Filter" field above the Tasks list and above the Jobs list hides the rows that do not contain every word typed, in any letter case (a task's name, source and destination; a job's title, source and destination); it only hides rows, so the count of running jobs, Stop All (running transfers) and Clean (inactive jobs) still include the hidden ones, and Ctrl+F moves the cursor into the filter of the Tasks or Jobs tab, whichever is current - #21
-   NEW: keyboard shortcuts for the main actions: Alt+I, Alt+S, Alt+T, Alt+L, Alt+M, Alt+V, F6, Shift+F5 and Alt+E on a remote tab (next to the existing F5, F7, F2, Del, Alt+U and Alt+D), Ctrl+1 to Ctrl+5 for the main tabs, Ctrl+R for the remote list, and Ctrl+Return, Ctrl+E and Ctrl+Shift+Return for Run, Edit and Dry Run in the Tasks tab; the full table is "Keyboard shortcuts" in the README - #94
-   NEW: uploads can send HTTP headers and S3 object tags: the "Extra Options" tab of an upload's Transfer dialog has an "Upload headers" panel with "Headers" (one `Name: value` per line, sent as rclone's `--header-upload` with Copy, Move, Sync and Bisync uploads) and, for a remote of type `s3`, "S3 object tags" (one `key=value` per line, at most 10, each key once, sent as one `X-Amz-Tagging` header); text that does not parse turns off Save task, Dry run and Run, and both fields are saved in tasks but not remembered between dialogs
-   NEW: an icon for teldrive remotes (an rclone build with the teldrive backend), and the `gcs`, `googlecloudstorage`, `gphotos` and `googlephotos` type spellings show the Google icon of the Google Cloud Storage and Google Photos remotes
-   FIXED: a folder Move with "Delete empty source directories" of a top-level folder (a bucket) of a Google Cloud Storage remote whose type is written `google cloud storage` or `googlecloudstorage` removed the emptied bucket afterwards: the remote list passed the first as `google_cloud_storage`, and the bucket rule did not know the second. Remote tabs now get the type rclone reports, and both spellings count as bucket-based
-   FIXED: with no current row in a remote tab, a multi-selection that included a top-level row (the remote's default folder, a typed path or a drive) left Delete, Copy and Move on, so Delete could purge the whole top-level folder; they are now off as for a single top-level row
-   FIXED: Ctrl+W on a remote tab only hid the tab: its widget stayed in memory until Rclone Browser quit, and closing the last remote tab did not go back to Remotes; it now closes the tab like the x button does
-   CHANGED: the mount warning on macOS names macFUSE and links to https://macfuse.github.io instead of the old FUSE for macOS page (https://osxfuse.github.io), and the one on Windows links to https://winfsp.dev instead of the old WinFsp page
-   CHANGED: the About dialog names manprint/RcloneBrowser for current development and maintenance, kapitainsky for upstream development and maintenance 2019-2020, and the upstream contributors
-   CHANGED: the tasks file (tasks.bin) has a new format version (10; 2.0.0 writes 8). Rclone Browser 2.0.0 and older cannot read it once this version has saved, edited, duplicated or deleted a task (a Run with a task name or "Auto task name" also saves one): they show no tasks and replace the file at their next save. To go back, copy tasks.bin before that first save, and keep the newer file too if you will return to this version

## [2.0.0] - 2026-10-22
Changes since 2.0.0-beta.1. The older `[2.0.0] - 2020-03-` section further down is upstream's development history, not this release.

-   NEW: a private `rclone rcd` backend lists folders; it listens on `127.0.0.1` with a random port and gets random credentials through its environment. `rclone lsjson` remains the fallback when the backend is unavailable or "Default rclone options" is set
-   NEW: remotes are created and edited in a native dialog: provider list with a filter, one question per page with rclone's help text, browser sign-in for OAuth backends. Cancel while creating removes the half-created remote
-   NEW: "Edit remote…" and "Advanced (terminal)…" in a remote's context menu; "Advanced (terminal)…" opens `rclone config` in a terminal
-   NEW: mounts started with a remote control port show a "Refresh cache" button (rclone's `vfs/refresh`)
-   NEW: protocol tests against isolated sftp, FTP, WebDAV and S3 (MinIO) servers in local containers (`scripts/dev.sh servers`)
-   NEW: "Copy command" in the Tasks context menu copies the command Run would start, one line per selected task; mount tasks carry no remote control credentials - #123, #176
-   NEW: "Duplicate" in the Tasks context menu copies the selected task as "<description> (copy)" - #139
-   NEW: a "Restart" button on a finished, failed or stopped transfer job starts the same transfer again as a new job - #118
-   NEW: "Ask before running a task" in Preferences (on by default) turns off the question before Run, Dry run and Restart - #144
-   NEW: "Terminal command" in Preferences (Linux and BSD) chooses the terminal for "Config" and "Advanced (terminal)…", before `$TERMINAL` and the built-in list - #175
-   NEW: README "FAQ and known limitations"; `docs/triage/upstream-issues.md` gives the fork's status for every open upstream issue, checked by `scripts/check-triage.py`
-   FIXED: copied commands of jobs, mounts and streams did not run when pasted into a shell; arguments are now quoted for the platform's shell - #226, #194
-   FIXED: the job panel changed height whenever a file started or finished - #169
-   FIXED: with both Include and Exclude patterns, excluded files were still copied because rclone applies every include rule first; the transfer now sends ordered `--filter` rules - #179
-   FIXED: moving a folder into a location that already has a folder of that name left the emptied source folder behind - #171
-   FIXED: "Create folder" asks for the name, keeps OK disabled for names rclone cannot create, can be cancelled and stops a hanging mkdir after 60 s - #220
-   FIXED: a missing or failing rclone quit the application at startup; a message with a Preferences button now says what is wrong - #159, #145, #209
-   FIXED: the main window could not be narrower than the button row of a remote tab (up to 1500 px with large buttons); the row now scrolls - #156, #228
-   FIXED: the Cancel button of the rename progress dialog stayed disabled while a rename hung
-   CHANGED: mount rc credentials reach rclone through the environment, never the command line; `--rc-user` and `--rc-pass` typed into the mount options are removed
-   CHANGED: mount scripts get `RCLONE_RC_USER`, `RCLONE_RC_PASS` and `RB_RC_PORT` in their environment; the positional arguments `$3` (rc user) and `$4` (rc password) still work but are deprecated
-   CHANGED: the main window code is split into `main_window.cpp` and `main_window_tasks.cpp`, guarded by a snapshot test of the window's widgets and actions
-   CHANGED: when both Include and Exclude are set, they reach rclone as ordered `--filter` rules (exclude, include, your Filter lines, `- **`); an `--exclude` typed into the extra options still follows rclone's include-first rule

## [2.0.0-beta.1] - 2026-10-22
Rclone Browser 2.x by the manprint fork. The [2.0.0] section below is upstream's unreleased development history that this fork builds on.

-   NEW: transfers read progress, per-file stats and errors from rclone's JSON log, so they work for any file name; `--log-file` is honoured
-   NEW: folder listings, export and the remote list use `rclone lsjson` and `rclone listremotes --json`; a failed listing shows a warning row with rclone's error
-   NEW: Docker development environment (`scripts/dev.sh`); unit and end-to-end test suites run in CI
-   NEW: macOS Apple Silicon (arm64) DMG and Windows ARM64 build
-   NEW: "Test" button in Preferences checks the selected rclone
-   NEW: configurable rclone releases repository for the update check (default `rclone/rclone`)
-   NEW: asynchronous update checks
-   NEW: a wrong config password asks again; a failing `RCLONE_PASSWORD_COMMAND` shows rclone's error
-   NEW: Nicolaius's customizations (thanks @Nicolaius): remote icon size as a multiplier (0.5 to 20, default 4.0), options to hide the Tasks, Queue and Scheduler tabs and the remote icon row, and a player chooser when the stream command lists several players separated by `|`
-   FIXED: error field always empty - #141
-   FIXED: size, bandwidth and remaining time empty with `--log-file` - #142
-   FIXED: file names with slashes and special characters in transfer output - #160 (progress is now read from rclone's JSON log)
-   FIXED: folder names ending with a space - #107
-   FIXED: names with `[ ]`, `( )` and other characters - #130
-   FIXED: sizes of Google Docs and other unknown sizes - #140 (listing via `rclone lsjson`)
-   FIXED: cancelled jobs kept running - #117
-   FIXED: lock file shared by all users; the lock is now per user on Linux - #162
-   FIXED: "Config" button opening an empty or broken terminal on Linux - #163, #172, #239
-   FIXED: config password prompt shown although `RCLONE_PASSWORD_COMMAND` is set - #79
-   CHANGED: minimum rclone is 1.75.0; older versions get a blocking dialog at startup
-   CHANGED: the update check for Rclone Browser targets manprint/RcloneBrowser
-   CHANGED: remotes are listed by name, case-sensitively (uppercase first)
-   CHANGED: tighter rows in the long list view of remotes
-   CHANGED: the remote icon size setting is a number; the old XS to XXL values convert automatically
-   CHANGED: logging and stats options in a transfer's extra options are ignored (see "Transfers and logging" in README)
-   CHANGED: Travis CI and AppVeyor removed; GitHub Actions builds every platform
-   CHANGED: no 32-bit, i386, armhf/Raspbian or Intel Mac builds are published any more

## [2.0.0][2.0.0] - 2020-03-
-   NEW: interface look and feel redisign - more space, more flexible and dynamic, more information, more cutomizations
-   NEW: added queueing functionality. Tasks can be queued for later excecution. Queue itself can be rearranged and edidted. It is persistent between application restart. And in addition user defined script can be run when all queued tasks are processed.
-   NEW: changed how tasks are handled - multiple actionable selections available now
-   NEW: added remotes tiles and list view - more remotes on one screen
-   NEWL added tasks view wrapping - more tasks on one screen
-   NEW: added configurable application font size
-   NEW: added configurable inteface buttons style and size
-   NEW: changed dark mode look on Windows and Linux
-   NEW: replaced all Qt generic icons with custom ones - more consistent look and feel
-   NEW: jobs are not deleted immediately after pressing close button. Now they enter "stopped" state
-   NEW: added "rclone about" command button - provides info about remote space (total/used/free)
-   NEW: getTree, getSize, getLink, getInfo and export dialogs are now modeless - they don't block main application window
-   NEW: remote actions e.g. getTree now have status info - "Running" and "Finished"
-   NEW: added new button for rclone check/cryptcheck
-   NEW: for Google drive added option to browse trash (--drive-trashed-only) - #82
-   NEW: added buttons to stop all running jobs and clean all innactive
-   NEW: added files deduplication option (rclone dedupe) for Google drive
-   NEW: added "copy rclone command to clipboard" for stream and mount jobs
-   FIXED: added all missing remotes icons including latest rclone 1.51 additions (SugarSync and memory)
-   FIXED: widgets layouts
-   FIXED: export files list encoding switched to UTF8 to fix characters support - issue #77 - Thank you @partment for PR #78
-   FIXED: parsing rclone options containing quotes and spaces e.g. --password-command="pass rclone/config" - issue #79 - Thank you @myelsukov for help
-   FIXED: job notificantion icon
-   FIXED: quitting the app from systray when "close to systray" is enabled
-   bunch of usual small tweaks and fixes

## [1.8.0][1.8.0] - 2020-02-17
-   NEW: http(s) proxy configuration for rclone
-   NEW: remotes icons size option selector
-   NEW: directories tree display for remotes
-   NEW: rclone extra default options for all operations (e.g. --fast-list)
-   NEW: added "Public Link" button to remote view
-   FIXED: option to show hidden files and folders was not always working as expected
-   FIXED: for sftp server default to home user directory (as normal sftp would do)
-   FIXED: an issue when on Windows local remote only allowed to browse drive C:
-   FIXED: problem using rclone and rclone.conf when path contained spaces
-   FIXED: bandwidth box on jobs tab is too small for fast connections
-   bunch of usual small tweaks and fixes

## [1.7.0][1.7.0] - 2019-11-27
-   NEW: built all releases with the latest Qt 5.13.2
-   NEW: changed Linux releases format to AppImage only
-   NEW: changed macOS release format to dmg image file
-   NEW: added installer for Windows releases - implemented using [Inno Setup](https://github.com/jrsoftware/issrc)
-   NEW: added Linux i386 release
-   NEW: changed macOS release compilation options to make it work on all macOS versions starting with 10.9
-   NEW: added portable mode for macOS and Linux
-   NEW: on Linux multiple terminals are tried for rclone config ($TERMINAL then gnome-terminal followed by xfce4-terminal, xterm, x-terminal-emulator and konsole)
-   NEW: enabled Qt HighDpiScaling - should help people with high DPI monitors
-   NEW: added dark mode - configurable via preferences or system setting (newer macOS) - thank you @noaione for initial PR
-   changed preferences window - added tabs to create more space for new options
-   fixed Windows portable mode
-   fixed mount/unmount on FreeBSD
-   disabled mount on OpenBSD and NetBSD (as not supported by rclone)
-   updated build and install for Linux - now all files will be installed in /usr/local root
-   fixed possible crashes when old rclone is used (with different version information output)
-   fixed an issue with long file names leading sometimes to inaccurate transfer progress bar display
-   added additional info to file progress bar tooltip - individual file stats
-   changed program icon
-   bunch of usual small tweaks and fixes

## [1.6.0][1.6.0] - 2019-10-27
-   fixed Windows mount/unmount (requires rclone v1.50+)
-   Rclone Browser checks now for used rclone version (mount is disabled in Windows if rclone <v1.50)
-   added default download/upload folders - configurable in settings
-   add default download/upload extra options - configurable in settings
-   added available updates' notifications for both Rclone Browser and rclone - can be turned on/off in settings
-   all mount options are configurable via settings - generic "rclone mount remote local" is used without any options specified
-   default mount option (in settings) is "--vfs-cache-mode writes"
-   Google Drive with "shared with me" option on is always mounted as read-only
-   Windows deployment includes now all required runtime files for users without MSVCR installed
-   added ftp, MS Azureblob and Google Photos remote icons
-   modified main application window status bar to save space
-   released binary for Windows 32 bits
-   released binary for armhf 32 bits - for Raspberry Pi running raspbian
-   bunch of usual small tweaks and fixes

## [1.5.3][1.5.3] - 2019-10-24
-   Windows only update - include all required runtime dll files

## [1.5.2][1.5.2] - 2019-09-27
-   code cleanup - clean compilation with -Werror enabled, GCC8 compilation fixed
-   add tooltips showing rclone options used to all transfer window options
-   Google "drive shared with me" caused multiple of issues - now all should work
-   as always small cosmetic UI improvements - still plenty to do but core functionality was first

## [1.5.1][1.5.1] - 2019-09-25
-   after task edit initiated by double click main window does not get proper focus back and subsequent Run click might lead to wrong task execution. For time being I disable double click edit - until proper fix is produced.

## [1.5][1.5] - 2019-09-25
-   tasks - jobs can be saved/edited/run/deleted. No need creating the same job again and again.
-   on Google drive DriveSharedWithMe can be mounted to local filesystem
-   DriveSharedWithMe checkbox is now disabled for non Google destinations - it is Google only feature and turning it on for other destinations does not make sense - could even crash the browser.
-   verbose option is now always on and has been removed from UI - which means that stats will be always displayed. No more wondering how long it is going to take for some long job to finish.
-   fixed an issue with local remote on Windows when local drive content was not properly displayed
-   replaced remote Amazon icon with generic S3 one. S3 became name on its own and almost de-facto standard in cloud access used by many rclone supported destinations
-   new application logo

## [1.4.1][1.4.1] - 2019-09-18
-   small GUI tweaks to make all progress fields always visible (they were too small for large transfers) and adjust some screen sizes to make all GUI elements visible
-   update all builds with latest Qt (5.13.1)

## [1.4][1.4] - 2019-08-23
-   Fix compliation errors and update all builds with latest Qt (5.13)
-   Fix Config button command
-   Further fix and tweak progress display. Add ETA and Total Size fields
-   Fix remotes icons display
-   Add sftp icon
-   Fix progress display for rclone > 1.37 (by DinCahill)
-   Add a Public Link option to the right-click menu (by DinCahill)
-   Add preference: Show hidden files and folders (by DinCahill)
-   Add Mega icon (by DinCahill)
-   Refresh when Shared is toggled (by DinCahill)
-   Disable Upload button for Shared (by DinCahill)
-   Support for shared Google Drive files. Enable the checkbox when you open a remote, and all rclone commands will be passed --drive-shared-with-me (by DinCahill)
-   Set cache mode for mounts (by DinCahill)
-   Fixed missing leading / in path (required for some SFTP servers) (by DinCahill)

## [1.2][1.2] - 2017-03-11
-   Calculate size of folders, issue #4
-   Copy transfer command to clipboard, issue #20
-   Support custom .rclone.conf location, #21
-   Export list of files, issue #27
-   Bugfix for folder refresh not working after rename, issue #30
-   Remember empty text fields in transfer dialog, issue #32
-   Error message when too old rclone version is selected
-   Support portable mode, issue #28
-   Create .deb packages, issue #26

## [1.1][1.1] - 2017-01-31
-   Added `--transfer` option in UI, issue #1
-   Supports encrypted `.rclone.conf` configuration file, issue #2
-   Fixed crash when canceling active stream
-   Added ETA tooltip for transfer progress bars
-   Allow to specify extra arguments for rclone, issue #7
-   Fix for browsing Hubic remotes, issue #10
-   Support high-dpi mode for macOS

## [1.0.0][1.0.0] - 2017-01-29
-   Allows to browse and modify any rclone remote, including encrypted ones
-   Uses same configuration file as rclone, no extra configuration required
-   Simultaneously navigate multiple repositories in separate tabs
-   Lists files hierarchically with file name, size and modify date
-   All rclone commands are executed asynchronously, no freezing GUI
-   File hierarchy is lazily cached in memory, for faster traversal of folders
-   Allows to upload, download, create new folders, rename or delete files and folders
-   Can process multiple upload or download jobs in background
-   Drag & drop support for dragging files from local file explorer for uploading
-   Streaming media files for playback in player like mpv or similar
-   Mount and unmount folders on macOS and GNU/Linux
-   Optionally minimizes to tray, with notifications when upload/download finishes

[1.9.0]: https://github.com/kapitainsky/RcloneBrowser/releases/tag/1.9.0
[1.8.0]: https://github.com/kapitainsky/RcloneBrowser/releases/tag/1.8.0
[1.7.0]: https://github.com/kapitainsky/RcloneBrowser/releases/tag/1.7.0
[1.6.0]: https://github.com/kapitainsky/RcloneBrowser/releases/tag/1.6.0
[1.5.3]: https://github.com/kapitainsky/RcloneBrowser/releases/tag/1.5.3
[1.5.2]: https://github.com/kapitainsky/RcloneBrowser/releases/tag/1.5.2
[1.5.1]: https://github.com/kapitainsky/RcloneBrowser/releases/tag/1.5.1
[1.5]: https://github.com/kapitainsky/RcloneBrowser/releases/tag/1.5
[1.4.1]: https://github.com/kapitainsky/RcloneBrowser/releases/tag/1.4.1
[1.4]: https://github.com/kapitainsky/RcloneBrowser/releases/tag/1.4
[1.2]: https://github.com/mmozeiko/RcloneBrowser/releases/tag/1.2
[1.1]: https://github.com/mmozeiko/RcloneBrowser/releases/tag/1.1
[1.0.0]: https://github.com/mmozeiko/RcloneBrowser/releases/tag/1.0.0
