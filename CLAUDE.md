# Ptolemy-Ports (PP) - instructions for Claude

Ports of dadanobel's Ptolemy to Linux amd64, Windows, Intel Macs and the
Raspberry Pi 5, for Alex (GitHub: alollini). Read docs/manual.txt first: it
has the plan, the decisions and why, and what is known. Update it every
round (the sections touched + one changelog line).

## Rules
- Take before writing: upstream, the two forks and ShapeShiftShaver (SSS)
  first. Smallest code, one code for all hosts; what belongs to one system
  stays in one small file.
- Order: exact and stable, then fast, then new features.
- Merge, never copy: upstream and the forks keep their history and names.
- Never push to dadanobel, PsychoSync or coreycusick. No issue, comment or
  pull request in anyone's repository without Alex's yes to the text.
- Our program has its own name, icon and settings; never touch Ptolemy's
  folders (~/Library/Application Support/Ptolemy) nor SSS's.
- No Apple, ATI or 3dfx file in the repository or in a release: no disk,
  ROM, driver or font. Test disks stay in the lab; work on copies.
- Commits: name alollini, 12020669+alollini@users.noreply.github.com.
  Never force-push.

## Thrift (Alex)
- GitHub: a push builds nothing. One workflow, started by Alex only, when
  there is a version to try. Downloads kept 3 days. No Git LFS.
- Tokens: read the lines needed, not whole files; tests print one line when
  they pass. Mechanical conversions: Sonnet. Design and bugs: Opus.
- Energy: the engine sleeps when the guest does; the window draws only what
  changed.

## Versions
p1, p2, p3... The number is in ports/version.h; notes in
docs/release-notes/pN.md; how, in docs/manual.txt, section 6. Before a push
that carries a version: ports/smoke.sh and ports/tests.sh in the lab.

## Not without Alex's yes
- Building or running the PowerPC -> x86-64 translator or its tests, here or
  on GitHub (docs/manual.txt, section 12). Once he has said yes, delete this
  line.

## Threads
docs/threads.txt is this project's mailbox, same format as SSS's. Each
thread writes only in its own repository. Start of a round: read SSS's
docs/threads.txt; end of a round: write here what changes for others.

## Alex
- Answers in French, .txt files rather than .md, reasons and confidence
  levels, full commands with full paths, sudo or not. No new procedure to
  remember: do the work, ask for one thing at a time.
