# SPDX-License-Identifier: GPL-2.0-or-later
# mail-account.py (Tiger's own Python 2.3; Mail is not running): the accounts of Mail that go through secure-mail ("localhost", no SSL).
#   first              an address that Mail has and that does not go through it yet: what to propose
#   any                says yes if Mail has an account at all
#   to ADDRESS NAME    the account of this address, as its owner made it, is turned to secure-mail; none: one is made
#   back               each account as it was; then, one a line, the addresses made here, which stay
# What an account was is kept in the user's own preferences (KEPT), before Mail's file changes. No password is read nor written.
import os, sys, plistlib
HOME = os.path.expanduser('~/Library/Preferences/')
MAIL, KEPT = HOME + 'com.apple.mail.plist', HOME + 'com.espacelollini.secure-mail.plist'
FIELDS = 'Hostname PortNumber SSLEnabled SMTPIdentifier Username'.split()
def read(path):
    if not os.path.exists(path): return plistlib.Plist()
    xml = path + '.new'
    if os.spawnlp(os.P_WAIT, 'plutil', 'plutil', '-convert', 'xml1', '-o', xml, path): sys.exit('plutil: ' + path)
    try: return plistlib.Plist.fromFile(xml)
    finally: os.remove(xml)
def write(path, what):
    os.umask(077)
    what.write(path + '.new'); os.rename(path + '.new', path)
def accounts(mail): return [a for a in mail.get('MailAccounts', []) if a.get('AccountType') in ('IMAPAccount', 'POPAccount')]
def addresses(a): return [x.lower() for x in list(a.get('EmailAddresses', [])) + [a.get('Username', '')] if '@' in x]
def sender(who): return 'localhost:' + who
def sends(d, who): return d.get('Hostname') == 'localhost' and d.get('Username') == who
mail, kept, what = read(MAIL), read(KEPT), sys.argv[1]
if what == 'first':
    for a in accounts(mail):
        if a.get('Hostname') != 'localhost' and addresses(a): print addresses(a)[0]; break
elif what == 'any':
    if accounts(mail): print 'yes'
elif what == 'to':
    who, name = sys.argv[2:4]
    plain = who.split('%')[0].lower()
    mine = [a for a in accounts(mail) if plain in addresses(a)]
    through = [a for a in mine if a.get('Hostname') == 'localhost']
    if through: print 'already'; sys.exit()
    if mine:
        a = mine[0]
        was = plistlib.Dict()
        for f in FIELDS:
            if a.has_key(f): was[f] = a[f]
        kept[who] = was; write(KEPT, kept)
        a['PortNumber'] = a['AccountType'] == 'POPAccount' and '110' or '143'
    else:
        kept[who] = 'made'; write(KEPT, kept)
        a = plistlib.Dict(AccountName=plain, AccountPath='~/Library/Mail/IMAP-%s@localhost' % plain, AccountType='IMAPAccount',
                          EmailAddresses=[plain], FullUserName=name.decode('utf-8', 'replace'), PortNumber='143')
        mail['MailAccounts'] = list(mail.get('MailAccounts', [])) + [a]
        if not [x for x in mail['MailAccounts'] if x.get('AccountType') == 'LocalAccount']: # Mail never used: its own folders
            mail['MailAccounts'].insert(0, plistlib.Dict(AccountPath='~/Library/Mail/Mailboxes', AccountType='LocalAccount', DraftsMailboxName='Drafts',
                SentMessagesMailboxName='Sent Messages', TrashMailboxName='Deleted Messages'))
        for k, v in ('TigerImportDone', 1), ('ReleaseNotesVersion', 3):
            if not mail.has_key(k): mail[k] = v
    # A Mail without an Outbox makes it at its first look for mail, and stops for ever if it must ask for a password then (Mail 2.1.3).
    box = '~/Library/Mail/Mailboxes/Outbox.mbox'
    if not mail.has_key('OutboxMailboxPath'):
        if not os.path.isdir(os.path.expanduser(box)): os.makedirs(os.path.expanduser(box))
        mail['OutboxMailboxPath'] = box
    a['Hostname'], a['SSLEnabled'], a['Username'], a['SMTPIdentifier'] = 'localhost', 'NO', who, sender(who)
    if not [d for d in mail.get('DeliveryAccounts', []) if sends(d, who)]:
        mail['DeliveryAccounts'] = list(mail.get('DeliveryAccounts', [])) + [plistlib.Dict(AccountType='SMTPAccount', AuthenticationScheme='PLAIN',
            Hostname='localhost', PortNumber='25', SSLEnabled='NO', ShouldUseAuthentication='YES', Username=who)]
    write(MAIL, mail)
    print mine and 'turned' or 'made'
elif what == 'back':
    for who in kept.keys():
        if kept[who] == 'made': print who; continue
        for a in accounts(mail):
            if a.get('Hostname') == 'localhost' and a.get('Username') == who: # still as this left it
                for f in FIELDS:
                    if kept[who].has_key(f): a[f] = kept[who][f]
                    elif a.has_key(f): del a[f]
        mail['DeliveryAccounts'] = [d for d in mail.get('DeliveryAccounts', []) if not sends(d, who)]
    if kept.keys():
        write(MAIL, mail); os.remove(KEPT)
