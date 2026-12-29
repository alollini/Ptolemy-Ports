#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""tiger.py FOLDER TOOLS.sit WORK - makes Reference-Tiger (ORCHESTRE 008): Mac OS X 10.4.11 on a new disk, nobody inside.
FOLDER: Alex's folder of originals, only read; TOOLS.sit: classic-mac-tools; WORK: a new folder, 15 GB. Sources are known by their SHA-256: another one is refused.
copy.sh makes the disk and copies what the packages say, in the single-user mode of a copy of Tiger-installed: no password asked."""
import gzip, hashlib, os, plistlib, shutil, struct, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
PORTS = os.path.dirname(HERE)
BANDS = '96f444c9872f5fc4df882b9d9b8fc18aadfe6c13a11a6f2c70c360f830f87940'  # Tiger-installed: sha256 of the bands' sha256sum list
PACKED = '507f6ed62b9e27d3591a398ff64ed90d955d67256c9767214978e264c746d008'  # the same disk moved by ports/lab/bundle.py
ORIGINALS = {'Mac_OS_9.2.2_Unsupported_G4.iso': 'a8e2efbaf4585d75991923878deffdd0742bea17e31a01a7697c4c24410c0ea4'}
NUMBER = 1
SIZE = 40 << 30
EXTRA = '''Library/Receipts
Library/Ptolemy Tools
Library/Widgets
System/Library/CoreServices/BootX
System/Library/Keychains/X509Anchors
System/Library/Keychains/X509Certificates
usr/bin/emacs-21.2.1
usr/share/emacs/21.2/etc/DOC'''
KEYS = dict(zip('abcdefghijklmnopqrstuvwxyz1234567890', range(4, 40))) | {'\n': 40, ' ': 44, '-': 45, '=': 46, '\\': 49, ';': 51, '.': 55, '/': 56}
SHIFT = {'|': '\\'}


def network():
    service = {'UserDefinedName': 'Built-in Ethernet', 'IPv4': {'ConfigMethod': 'DHCP'}, 'IPv6': {'ConfigMethod': 'Automatic'}, 'DNS': {},
               'Interface': {'DeviceName': 'en0', 'Hardware': 'Ethernet', 'Type': 'Ethernet', 'UserDefinedName': 'Built-in Ethernet'}}
    return plistlib.dumps({
        'CurrentSet': '/Sets/0', 'NetworkServices': {'0': service},
        'Sets': {'0': {'UserDefinedName': 'Automatic', 'Network': {'Global': {'IPv4': {'ServiceOrder': ['0']}},
                                                                    'Service': {'0': {'__LINK__': '/NetworkServices/0'}}}}},
        'System': {'Network': {'HostNames': {'LocalHostName': 'Macintosh'}}, 'System': {'ComputerName': 'Macintosh', 'ComputerNameEncoding': 0}}}).decode()


def typed(text, at):
    """the engine's --input-script: a line typed on its keyboard, from the second AT"""
    out = []
    for c in text:
        for key, down in ([(225, 1)] if c in SHIFT else []) + [(KEYS[SHIFT.get(c, c)], 1), (KEYS[SHIFT.get(c, c)], 0)] + ([(225, 0)] if c in SHIFT else []):
            at += .03
            out.append(f'{at:.2f} key {key} {down}\n')
    return ''.join(out)


def fingerprint(disk):
    h = hashlib.sha256()
    for n in sorted(os.listdir(disk + '/bands'), key=str.encode):
        h.update(f"{hashlib.file_digest(open(f'{disk}/bands/{n}', 'rb'), 'sha256').hexdigest()}  bands/{n}\n".encode())
    return h.hexdigest()


def source(folder):
    d = f'{folder}/Tiger-installed.sparsebundle'
    if fingerprint(d) != BANDS:
        p = subprocess.run([sys.executable, PORTS + '/lab/bundle.py', 'pack', d], stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True)
        if PACKED not in p.stderr:
            sys.exit('Tiger-installed.sparsebundle is not the one of the manifest')
    return os.path.realpath(d)


def new_disk(path):
    """an empty .sparsebundle: Apple's partition map and one HFS+ partition, with the word that copy.sh looks for at its head"""
    os.makedirs(path + '/bands')
    info = {'CFBundleInfoDictionaryVersion': '6.0', 'band-size': 1 << 20, 'bundle-backingstore-version': 1,
            'diskimage-bundle-type': 'com.apple.diskimage.sparsebundle', 'size': SIZE}
    for x in 'Info.plist', 'Info.bckup':
        plistlib.dump(info, open(f'{path}/{x}', 'wb'))
    open(path + '/token', 'w').close()
    n = SIZE // 512
    head = bytearray(512 * 66)
    head[:8] = b'ER' + struct.pack('>HI', 512, n)
    for i, (name, kind, start, count) in enumerate([(b'Apple', b'Apple_partition_map', 1, 63), (b'Macintosh HD', b'Apple_HFS', 64, n - 64 - 16),
                                                    (b'', b'Apple_Free', n - 16, 16)]):
        head[512 * (i + 1):512 * (i + 1) + 92] = struct.pack('>2sHIII32s32sIII', b'PM', 0, 3, start, count, name, kind, 0, count, 0x33 if i < 2 else 0)
    head[512 * 64:512 * 64 + 16] = b'REFERENCE-TIGER\n'
    open(path + '/bands/0', 'wb').write(head)


def original(folder, name):
    if hashlib.file_digest(open(f'{folder}/{name}', 'rb'), 'sha256').hexdigest() != ORIGINALS[name]:
        sys.exit(name + ' is not the one of the manifest')
    return f'{folder}/{name}'


def put(place, data, rsrc, finder):
    """a Mac's file as the shared folder keeps it: its data, and the rest in a "._" file, the Finder's part first"""
    os.makedirs(os.path.dirname(place), exist_ok=True)
    open(place, 'wb').write(data)
    open(os.path.join(os.path.dirname(place), '._' + os.path.basename(place)), 'wb').write(
        struct.pack('>II16xH6I', 0x51607, 0x20000, 2, 9, 50, 32, 2, 82, len(rsrc)) + finder.ljust(32, b'\0') + rsrc)


def pieces(folder, tools, share):
    """what the second half takes, in the shared folder"""
    from machfs import Volume  # pip install machfs
    v = Volume()
    v.read(open(original(folder, 'Mac_OS_9.2.2_Unsupported_G4.iso'), 'rb').read()[335 * 512:])
    for name in 'MacOS9LivesMR.img', 'SimpleText':
        put(f'{share}/{name}', v[name].data, v[name].rsrc, v[name].type + v[name].creator + struct.pack('>H', v[name].flags))
    subprocess.run(['unar', '-q', '-forks', 'hidden', '-o', share, tools], check=True, stdout=subprocess.DEVNULL)
    for d, _, names in os.walk(share):  # a file that has only a resource fork
        for n in names:
            if n.startswith('._') and not os.path.exists(f'{d}/{n[2:]}'):
                open(f'{d}/{n[2:]}', 'w').close()
    subprocess.run(['sh', PORTS + '/tiger/app.sh', share], check=True, stdout=subprocess.DEVNULL)
    for x in 'classic.list', 'settle.sh', 'pieces.py':
        shutil.copy(f'{HERE}/{x}', share)


class Mac:
    """the new disk started in a window of its own, on a screen that nobody sees; obeys through the Tools' channel"""
    def __init__(s, work):
        s.home, s.env = work + '/home', dict(os.environ, HOME=work + '/home', DISPLAY=':90', SDL_AUDIODRIVER='dummy', PP_NOGUI='1')
        s.screen = subprocess.Popen(['Xvfb', ':90', '-screen', '0', '1024x768x24'], stderr=subprocess.DEVNULL)
        time.sleep(2)
        s.pp = subprocess.Popen([work + '/ptolemy-ports', '--fusion'], env=s.env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        s.ready()

    def ready(s):
        """its desktop is there, and the shared folder"""
        time.sleep(30)
        for _ in range(100):
            if s.do('test -d /Volumes/share && echo here', 5) == 'here':
                return time.sleep(10)
            time.sleep(3)
        sys.exit('the new disk does not start')

    def do(s, line, wait=120, root=False):
        channel = f'{s.home}/.config/Ptolemy-Ports/tools.{s.pp.pid}'
        line = f"echo user | sudo -S -p '' sh -c '{line}'" if root else line
        r = subprocess.run([sys.executable, '-I', PORTS + '/../tools/agentctl.py', '--socket', channel, '--timeout', str(wait), '--', '/bin/sh', '-c', line],
                           capture_output=True, text=True)
        return r.stdout.strip()

    def hand(s, *what):
        """the mouse and the keyboard: click X Y, key NAME; and the seconds to wait after"""
        subprocess.run(['xdotool', *(['mousemove', *what[1:3], 'sleep', '.5', 'click', '1'] if what[0] == 'click' else what[:2]), 'sleep', what[-1]], env=s.env)

    def picture(s, file):
        subprocess.run(['import', '-window', 'root', file], env=s.env)

    def end(s):
        s.do("osascript -e 'tell application \"Finder\" to shut down'", 20)
        code = s.pp.wait(120)
        s.screen.terminate()
        return code


def first(folder, work):
    d = source(folder)
    subprocess.run(['cp', '-a', '--reflink=auto', d, work + '/source.sparsebundle'], check=True)
    new_disk(work + '/Reference-Tiger.sparsebundle')
    s = open(HERE + '/copy.sh').read().replace("echo 'EXTRA'", f"echo '{EXTRA}'").replace('NETWORK\n', network())
    s = s.encode() + b'\n' * (-len(s.encode()) % 2048)
    open(work + '/copy.cdr', 'wb').write(s + bytes(1 << 20))
    line = f'dd if=/dev/rdisk%d bs=2k count={len(s) // 2048}|sh\n'
    open(work + '/keys', 'w').write(typed('\n' + line % 1, 25) + typed(line % 2, 40))
    t = time.time()
    r = subprocess.run([PORTS + '/build/ptolemy-ports', '--rom', PORTS + '/openbios-ppc', '--radeon-fast', '--cpu', '7447a', '--ram-mb', '1536',
                        '--disk', work + '/source.sparsebundle', '--usb-disk', work + '/Reference-Tiger.sparsebundle', '--cd', work + '/copy.cdr',
                        '--nvram', work + '/nvram.bin', '--of', 'auto-boot?=true', '--of', 'boot-args=-s', '--input-script', work + '/keys',
                        '--shots', work + '/shots', os.environ.get('SHOTS', '60'), '--seconds', '3600'], stdout=open(work + '/out.txt', 'w'), stderr=subprocess.STDOUT)
    print(f'first half: exit {r.returncode}, {time.time() - t:.0f} s')



def second(folder, tools, work):
    """the new disk starts by itself: Classic, our tools, then nothing stays of the making"""
    share = work + '/share'
    os.makedirs(share), os.makedirs(work + '/home')
    pieces(folder, tools, share)
    for x in 'build/ptolemy-ports', 'openbios-ppc':
        shutil.copy(f'{PORTS}/{x}', work)
    open(work + '/PtolemyTools.dmg', 'wb').write(gzip.open(PORTS + '/PtolemyTools.dmg.gz').read())
    open(work + '/prefs', 'w').write('disk Reference-Tiger.sparsebundle\nextfs share\nsettingsatstart false\nhistory 0\nramsize 1610612736\ncpu 7447a\n')
    mac = Mac(work)
    mac.do('killall "Software Update"')
    print(mac.do('sh /Volumes/share/settle.sh classic 2>&1', 600, True))
    mac.do('osascript -e "tell application \\"Finder\\" to restart"', 10)
    mac.ready()
    mac.do('open "/System/Library/CoreServices/Classic Startup.app"')
    time.sleep(15)
    mac.hand('key', 'Return', '60')  # "Classic needs to update files": Update
    print(mac.do('tr "\\r" "\\n" < "/System Folder/Classic Update Log.txt"; ps axww | grep -c "[T]ruBlue"'))
    name = next(n for n in os.listdir(share) if n.startswith('Classic Mac Tools'))
    mac.do(f'ditto --rsrc "/Volumes/share/{name}" "$HOME/Desktop/{name}"; open "$HOME/Desktop/{name}/Installer"', 300)
    time.sleep(20)
    for i in 1, 2:  # Install, then Quit in the same place
        mac.picture(f'{work}/installer-{i}.png')
        mac.hand('click', '737', '543', '12')
    print(mac.do('ls "/Applications (Mac OS 9)/Classic Mac Tools" "/System Folder/Control Panels/UX fixer"'))
    mac.do('osascript -e "tell application \\"Finder\\" to restart"', 10)
    mac.ready()
    inside = mac.do('python /Volumes/share/pieces.py "/System Folder/Extensions" "/System Folder/Control Panels"')
    mac.do('osascript -e "tell application \\"Finder\\" to close every window"')
    print(mac.do('sh /Volumes/share/settle.sh tidy 2>&1', 600, True))
    print('second half: exit', mac.end())
    disk, made = work + '/Reference-Tiger.sparsebundle', work + '/made.sparsebundle'  # what the making has erased goes too: bundle.py leaves out free blocks
    os.rename(disk, made)
    pack = subprocess.Popen([sys.executable, PORTS + '/lab/bundle.py', 'pack', made], stdout=subprocess.PIPE)
    subprocess.run([sys.executable, PORTS + '/lab/bundle.py', 'unpack', disk], stdin=pack.stdout, check=True)
    sheet(folder, tools, work, inside)


def sheet(folder, tools, work, inside):
    """what goes with the disk: what it is made of, and how to know it again"""
    disk = work + '/Reference-Tiger.sparsebundle'
    commit = subprocess.run(['git', '-C', HERE, 'log', '-1', '--format=%h', '--abbrev=12', '--', HERE, PORTS + '/tiger'], capture_output=True, text=True).stdout.strip()
    known = hashlib.file_digest(open(tools, 'rb'), 'sha256').hexdigest()
    bands = os.listdir(disk + '/bands')
    open(work + '/Reference-Tiger.txt', 'w').write(f"""Reference-Tiger, number {NUMBER}, {time.strftime('%Y-%m-%d')}. Never published: Apple's files.
Mac OS X 10.4.11 with Classic 9.2.2, for Ptolemy-Ports. Work on a copy; read only everywhere.
Account "User" (short name: user), administrator; password: user. Computer: Macintosh. It opens its session by itself.
Keyboard: French. Language: English first, then French, German, Spanish, Italian (System Preferences, International).

Made by ports/reference/tiger.py of Ptolemy-Ports, commit {commit}, from
  Tiger-installed.sparsebundle       {BANDS}
  Mac_OS_9.2.2_Unsupported_G4.iso    {ORIGINALS['Mac_OS_9.2.2_Unsupported_G4.iso']}
  {os.path.basename(tools):34} {known}
  10.4.13 alollini, ports/tiger of the same commit

The image: {len(bands)} bands, SHA-256 of all (as for Tiger-installed in the manifest):
  {fingerprint(disk)}
To do it again, in the .sparsebundle folder:
  find bands -type f | LC_ALL=C sort | xargs sha256sum | sha256sum

Mac OS X: what the receipts of Apple's packages say, 10.4.11 combo, Security Update 2009-005, Safari 4.1.3, Java Release 9,
QuickTime 7.5.5, and the packages 1 to 14 of Tiger-installed. Classic, each piece and its version:

{inside}
""")


def main():
    folder, tools, work = map(os.path.abspath, sys.argv[1:4])
    os.path.exists(work) or os.mkdir(work)
    os.path.exists(work + '/source.sparsebundle') or first(folder, work)
    second(folder, tools, work)


if __name__ == '__main__':
    main()
