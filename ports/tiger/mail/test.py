#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# test.py BEARSSL [PROGRAM...] - secure-mail against servers of this computer: names, certificates, IMAP, POP, SMTP, the refusals. PROGRAM: how
# to start it (the .host of this source by default, made with the test's own authority). One line when all is right.
# test.py BEARSSL serve ADDRESS OUT: the same servers on their true ports (root), every name at ADDRESS, and Tiger's program for them in OUT:
# for a Mac whose name server is ADDRESS.
import base64, os, socket, ssl, subprocess, sys, tempfile, threading
W, HERE = tempfile.mkdtemp(), os.path.dirname(os.path.abspath(__file__))
sh = lambda c: subprocess.run(c, shell=True, check=True, cwd=W, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
NAMES = 'imap.gmail.com smtp.gmail.com pop.gmail.com mail.gandi.net imap.own.test smtp.mail.me.com'.split()
sh('openssl req -x509 -newkey rsa:2048 -nodes -keyout ca.key -out ca.pem -days 30 -subj /CN=TestCA -addext basicConstraints=critical,CA:TRUE')
sh('openssl ecparam -genkey -name prime256v1 -out s.key; openssl req -new -key s.key -out s.csr -subj /CN=x')
open(W + '/ext', 'w').write('subjectAltName=' + ','.join('DNS:' + n for n in NAMES))
sh('openssl x509 -req -in s.csr -CA ca.pem -CAkey ca.key -CAcreateserial -days 30 -extfile ext -out s.pem')
sh('openssl req -x509 -newkey rsa:2048 -nodes -keyout bad.key -out bad.pem -days 30 -subj /CN=imap.bad.test -addext subjectAltName=DNS:imap.bad.test')
sh("'%s/make.sh' '%s' ca.pem '%s/prog'" % (HERE, sys.argv[1], W))
SERVE = sys.argv[2:3] == ['serve']
PROGRAM, BASE, BIG = sys.argv[2:] or [W + '/prog.host'], 0 if SERVE else 20000 + os.getpid() % 20000, os.urandom(150000)
HOST, ADDRESS = ('', socket.inet_aton(sys.argv[3])) if SERVE else ('127.0.0.1', b'\x0a\1\2\3')
good = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); good.load_cert_chain(W + '/s.pem', W + '/s.key'); good.maximum_version = ssl.TLSVersion.TLSv1_2
bad = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); bad.load_cert_chain(W + '/bad.pem', W + '/bad.key')
asked, seen = [], []
def serve(port, what, context):
	s = socket.create_server((HOST, BASE + port))
	def one(c):
		try:
			if context:
				def named(sock, n, _):
					asked.append(n)
					if n == 'imap.bad.test': sock.context = bad
				context.sni_callback = named
				c = context.wrap_socket(c, server_side=True)
			what(c)
		except (OSError, ssl.SSLError): pass
		c.close()
	def all_():
		while 1: threading.Thread(target=one, args=(s.accept()[0],), daemon=True).start()
	threading.Thread(target=all_, daemon=True).start()
def line(c):
	b = b''
	while not b.endswith(b'\n'):
		x = c.recv(1)
		if not x: raise OSError
		b += x
	return b
def imap(c):
	c.sendall(b'* OK hello\r\n')
	while 1:
		l = line(c); seen.append(l); tag = l.split()[0]
		if b'LOGIN' in l:
			c.sendall(b'* CAPABILITY IMAP4rev1 IDLE\r\n' + tag + (b' OK in\r\n' if b'right' in l else b' NO [ALERT] wrong password\r\n'))
		elif b'LOGOUT' in l: c.sendall(b'* BYE\r\n' + tag + b' OK\r\n'); return
		elif b'FETCH' in l: c.sendall(b'* 1 FETCH {%d}\r\n' % len(BIG) + BIG + b')\r\n' + tag + b' OK\r\n')
		elif b'APPEND' in l:
			n, got = int(l.split(b'{')[1].split(b'}')[0]), b''
			c.sendall(b'+ go\r\n')
			while len(got) < n: got += c.recv(65536)
			c.sendall(tag + (b' OK same\r\n' if got == BIG else b' NO other\r\n'))
def pop(c):
	c.sendall(b'+OK hello\r\n')
	while 1:
		l = line(c); seen.append(l); c.sendall(b'-ERR no\r\n' if b'wrong' in l else b'+OK 2 320\r\n')
def smtp(c, start=False):
	c.sendall(b'220-two lines\r\n220 hello\r\n')
	while 1:
		l = line(c); seen.append(l)
		if l.startswith(b'EHLO'): c.sendall(b'250-x\r\n250-STARTTLS\r\n250 AUTH PLAIN\r\n')
		elif l.startswith(b'STARTTLS'): c.sendall(b'220 go\r\n'); c = good.wrap_socket(c, server_side=True)
		elif l.startswith(b'AUTH'): c.sendall(b'235 in\r\n' if b'right' in base64.b64decode(l.split()[2]) else b'535-5.7.8 no\r\n535 5.7.8 see the app passwords\r\n')
		elif l == b'DATA\r\n':
			c.sendall(b'354 go\r\n')
			while l != b'.\r\n': l = line(c); SERVE and print(l.decode().rstrip(), flush=True)
			c.sendall(b'250 kept\r\n')
		elif l.startswith(b'QUIT'): c.sendall(b'221 bye\r\n'); return
		else: c.sendall(b'250 ok\r\n')
for p, w, c in (993, imap, good), (995, pop, good), (465, smtp, good), (587, smtp, None):
	if str(p) not in os.environ.get('SKIP', '').split(): serve(p, w, c)
def dns():
	s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.bind((sys.argv[3], 53) if SERVE else (HOST, BASE))
	while 1:
		q, who = s.recvfrom(600); n, i = [], 12
		while q[i]: n.append(q[i + 1:i + 1 + q[i]].decode()); i += 1 + q[i]
		n, t, end = '.'.join(n), q[i + 2], q[12:i + 5]
		wire = lambda m: b''.join(bytes([len(x)]) + x.encode() for x in m.split('.')) + b'\0'
		rr = lambda t, d: b'\xc0\x0c\0' + bytes([t]) + b'\0\1\0\0\0\x3c' + len(d).to_bytes(2, 'big') + d
		mx = {'espace.test': [(50, 'fb.mail.gandi.net'), (10, 'spool.mail.gandi.net')], 'ms.test': [(0, 'ms-test.mail.protection.outlook.com')]}.get(n, [])
		a = [rr(15, p.to_bytes(2, 'big') + wire(m)) for p, m in mx] if t == 15 else [] if 'nowhere' in n else [rr(5, wire('alias.' + n)), rr(1, ADDRESS)]
		s.sendto(q[:2] + b'\x81\x80\0\1' + len(a).to_bytes(2, 'big') + b'\0\0\0\0' + end + b''.join(a), who)
threading.Thread(target=dns, daemon=True).start()
if SERVE:
	sh("cp prog '%s'" % os.path.abspath(sys.argv[4])); print('serving, keys in', W, flush=True); threading.Event().wait()
open(W + '/resolv', 'w').write('search x\nnameserver 10.0.2.3\n')
wrong = []
def talk(kind, *steps):
	a, b = socket.socketpair()
	p = subprocess.Popen(PROGRAM + [kind], stdin=b, stdout=b, env=dict(os.environ, RESOLV=W + '/resolv', TEST_DNS=str(BASE), TEST_PORT=str(BASE)))
	b.close(); a.settimeout(30); got = b''
	for send, want in steps:
		if send: a.sendall(send)
		got = b''
		try:
			while want not in got:
				x = a.recv(65536)
				if not x: break
				got += x
		except OSError: pass
		if want not in got: wrong.append('%s: %r: %r, not %r' % (kind, send[:50], got[-200:], want)); break
	a.close()
	try: p.wait(10)
	except subprocess.TimeoutExpired: p.kill(); wrong.append(kind + ': it stays when Mail has gone')
	return got
r = talk('imap', (b'', b'Secure Mail\r\n'), (b'1 CAPABILITY\r\n', b'1 OK'), (b'2 LOGIN "a@gmail.com" "wrong"\r\n', b'2 NO [ALERT] wrong'), (b'3 LOGIN "a@gmail.com" "right \\"q\\""\r\n', b'3 OK in'),
	(b'4 FETCH 1\r\n', b'4 OK'), (b'5 APPEND x {%d}\r\n' % len(BIG), b'+ go'), (BIG, b'5 OK same'))
if b'3 LOGIN "a@gmail.com" "right \\"q\\""\r\n' not in seen: wrong.append('the password is not the same on the way')
talk('imap', (b'1 LOGIN {13}\r\n', b'+ go on'), (b'a@espace.test {5}\r\n', b'+ go on'), (b'right\r\n', b'1 OK')); 'mail.gandi.net' in asked or wrong.append('MX: gandi not found')
talk('imap', (b'1 LOGIN a@own.test right\r\n', b'1 OK')); 'imap.own.test' in asked or wrong.append('own.test')
talk('imap', (b'1 LOGIN a@else.test%imap.own.test right\r\n', b'1 OK'))
talk('imap', (b'1 LOGIN a@bad.test right-secret\r\n', b'certificate is not good')); any(b'right-secret' in l for l in seen) and wrong.append('a password went to a false server')
for who, why in (b'a@ms.test', b'Microsoft'), (b'a@nowhere.test', b'no such server'), (b'plain', b'whole address'): talk('imap', (b'1 LOGIN ' + who + b' x\r\n', why))
talk('pop', (b'USER a@gmail.com\r\nPASS wrong\r\n', b'-ERR no'), (b'USER a@gmail.com\r\n', b'+OK'), (b'PASS right\r\n', b'+OK 2 320'), (b'STAT\r\n', b'+OK 2 320'))
plain = lambda u, p: base64.b64encode(b'\0' + u + b'\0' + p)
talk('smtp', (b'EHLO x\r\n', b'250 SIZE'), (b'MAIL FROM:<a>\r\n', b'530'), (b'AUTH PLAIN ' + plain(b'a@gmail.com', b'right') + b'\r\n', b'235'), (b'MAIL FROM:<a>\r\n', b'250 ok'))
talk('smtp', (b'EHLO x\r\n', b'250 SIZE'), (b'AUTH LOGIN\r\n', b'334'), (base64.b64encode(b'a@icloud.com') + b'\r\n', b'334'), (base64.b64encode(b'right') + b'\r\n', b'235'), (b'MAIL FROM:<a>\r\n', b'250 ok'))
talk('smtp', (b'EHLO x\r\n', b'250 SIZE'), (b'AUTH PLAIN\r\n', b'334'), (plain(b'a@gmail.com', b'no') + b'\r\n', b'app passwords'))
def asks(who, want, skip=''):
	r = subprocess.run(PROGRAM + ['test', who], stdout=subprocess.PIPE, env=dict(os.environ, RESOLV=W + '/resolv', TEST_DNS=str(BASE), TEST_PORT=str(BASE), TEST_SHUT=skip)).stdout.decode()
	want in r or wrong.append('test %s: %r, not %r' % (who, r, want))
asks('a@espace.test', 'mail.gandi.net\n'); asks('a@bad.test', 'certificate is not good'); asks('a@nowhere.test', 'no such server'); asks('plain', 'whole address')
asks('a@espace.test', 'mail.gandi.net\n', '465'); asks('a@espace.test', 'cannot be reached', '993')
subprocess.run(['rm', '-rf', W])
print('\n'.join(wrong) or 'secure-mail: right'); sys.exit(bool(wrong))
