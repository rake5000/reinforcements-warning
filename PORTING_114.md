# DK2 1.14 port

Recovered baseline: 51d9fd2ca0eefb44177aae03904ce1c9d3a347e8 (0.4.1-dev).
Previous provisional work is retained in history; source tree is built from recovery, not a textual merge. Reapplied pre-registration native render guards and unsupported-version tests; recovered high-index, map-pointer, wave details and projection tests remain authoritative.

Candidate 0.4.2-dev: 112 legacy path, shared 113/114 modern path, separate exact build profiles. 114 client/server/GUI/ImGui global addresses, type identities and render RVAs are from the prior dedicated private audit 46764114440; same audit verifies GameServer base and 12000-entry array, Trigger_Server/Waypoints_Server base layout and vtable slots. Recovered 113 runtime field audit is applied to both modern builds; modern PE timestamp and image size checked before registration. 114 font methods are resolved by name, range-checked and must be uniquely identified and compared against the audited 113 implementations by private validation. No relocation delta used.

The prior workflow compiled and passed old fixtures, but its final PowerShell step inherited the last unsupported-build symtest exit status even though its recorded baseline outcomes matched expectations (112 ready, 113/114 rejected). The new workflow requires all three supported versions and independently verifies native evidence. No in-game result is claimed.

See REGRESSION_REQUIREMENTS.md and private validation branch test/validate-rw-114. No package is an acceptance result until the exact revision passes the dedicated gates.
