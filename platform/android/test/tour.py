"""Taps through the app on an emulator, checks what is on screen, and keeps screenshots."""
import re, subprocess, sys, time, xml.etree.ElementTree as ET
OUT = sys.argv[1]; bad = []; n = 0
def sh(*a, **k): return subprocess.run(('adb',) + a, capture_output=True, timeout=90, **k)
def nodes():
    for _ in range(6):
        sh('shell', 'rm', '-f', '/sdcard/u.xml'); sh('shell', 'uiautomator', 'dump', '/sdcard/u.xml')
        x = sh('exec-out', 'cat', '/sdcard/u.xml').stdout.decode('utf8', 'replace')
        try: r = ET.fromstring(x)
        except ET.ParseError: time.sleep(.5); continue
        l = []
        for e in r.iter('node'):
            b = list(map(int, re.findall(r'-?\d+', e.get('bounds'))))
            if b[2] > b[0] and b[3] > b[1]: l.append((e.get('text') or '', e.get('content-desc') or '', b, e.get('clickable') == 'true'))
        return l
    return []
def find(s, last=False):
    l = nodes()
    for test in (lambda t, d: s in (t, d), lambda t, d: t.startswith(s) or d.startswith(s)):
        h = [x for x in l if test(x[0], x[1])]
        if h: return h[-1 if last else 0]
def tap(s, last=False, wait=.7):
    x = find(s, last)
    if not x: bad.append('no "%s" to tap' % s); print('MISSING', s, [a or b for a, b, _, _ in nodes()][:60]); return False
    b = x[2]; at((b[0] + b[2]) // 2, (b[1] + b[3]) // 2, wait); return True
def at(x, y, wait=.7): sh('shell', 'input', 'tap', str(x), str(y)); time.sleep(wait)
def swipe(x, y, X, Y, ms=400, wait=.8): sh('shell', 'input', 'swipe', *map(str, (x, y, X, Y, ms))); time.sleep(wait)
def back(): sh('shell', 'input', 'keyevent', '4'); time.sleep(.7)
def see(s):
    ok = find(s) is not None
    print('ok  ' if ok else 'FAIL', 'sees', s)
    if not ok: bad.append('does not show "%s"' % s); print([a or b for a, b, _, _ in nodes()][:60])
def shot(name):
    global n; n += 1
    open('%s/%02d_%s.png' % (OUT, n, name), 'wb').write(sh('exec-out', 'screencap', '-p').stdout)
def alive():
    if not sh('shell', 'pidof', 'com.insccoin.picomarket').stdout.strip(): bad.append('the app is not running'); return False
    return True
sh('logcat', '-c'); sh('shell', 'am', 'start', '-W', '-n', 'com.insccoin.picomarket/.MainActivity'); time.sleep(4)
see('New game'); shot('home')
tap('New game', wait=2); see('Companies'); shot('newgame'); tap('Start', last=True, wait=2); see('Market'); shot('market')
tap('Show as a heatmap'); shot('heat'); tap('Show as a list')
at(500, 900, 1.5); see('Order book' if find('Order book') else 'Buy'); shot('asset')
sh('shell', 'input', 'motionevent', 'DOWN', '300', '1000'); time.sleep(.3); sh('shell', 'input', 'motionevent', 'MOVE', '600', '1005'); time.sleep(.5); shot('scrub'); sh('shell', 'input', 'motionevent', 'UP', '600', '1005'); time.sleep(.5)
swipe(500, 1700, 500, 700); shot('asset_down')
tap('Buy', last=True, wait=1.2); shot('buy')
s = find('Amount'); b = s[2] if s else [100, 1200, 900, 1300]
swipe(b[0] + 120, (b[1] + b[3]) // 2, (b[0] + b[2]) // 2, (b[1] + b[3]) // 2); shot('buy_dragged')
tap('Limit', wait=1.2); see('Place buy order'); shot('limit')
tap('Protect this trade'); swipe(540, 1500, 540, 900); tap('Stop-loss'); see('Place buy order'); shot('protect'); tap('Place buy order', wait=1.5)
tap('Portfolio'); tap('Orders'); see('Limit'); shot('orders'); tap('Change', wait=1.5); see('Save changes'); shot('change'); tap('Stop'); back(); tap('Cancel', wait=1.5); see('Nothing is waiting')
tap('Market'); at(500, 900, 1.5); tap('Buy', last=True, wait=1.2); tap('25%'); tap('Buy ', last=True, wait=1.5); shot('bought')
tap('Portfolio'); tap('Holdings'); see('Since you started'); time.sleep(3); shot('portfolio')
tap('Clock and speed', wait=1.5); shot('clock'); tap('1 month', wait=4); back(); shot('month'); p = find('Play')[2]; at(p[0] + 60, p[1] + 60, 8); shot('running'); at(p[0] + 60, p[1] + 60, 2)
tap('World', wait=1); shot('news'); tap('Economy'); shot('economy'); tap('Rivals'); shot('rivals')
tap('Bank', wait=1); shot('bank'); at(500, 1300, 1); shot('desk'); tap('Borrow'); shot('borrow'); back()
tap('More'); shot('more'); tap('Futures and currencies'); shot('futures'); at(500, 1000, 1); shot('ticket'); back(); tap('Back'); tap('Settings'); shot('settings'); tap('Back'); tap('Sandbox'); tap('Every stock falls', wait=1); shot('sandbox'); tap('Back')
tap('Saved games'); tap('Save here', wait=1.5); shot('saves'); tap('Back')
tap('Portfolio'); tap('Insight'); shot('insight'); tap('Activity'); shot('activity')
sh('shell', 'settings', 'put', 'system', 'accelerometer_rotation', '0'); sh('shell', 'settings', 'put', 'system', 'user_rotation', '1'); time.sleep(3); tap('Market'); shot('landscape'); sh('shell', 'settings', 'put', 'system', 'user_rotation', '0'); time.sleep(3)
sh('shell', 'input', 'keyevent', '3'); time.sleep(2); sh('shell', 'am', 'force-stop', 'com.insccoin.picomarket'); time.sleep(1); sh('shell', 'am', 'start', '-W', '-n', 'com.insccoin.picomarket/.MainActivity'); time.sleep(4)
see('Continue'); shot('continue'); tap('Continue', wait=2); see('Market')
tap('Market'); at(500, 900, 1.5); see('LUMP' if find('LUMP') else 'Quote' if find('Quote') else 'Buy'); swipe(500, 1700, 500, 1100); tap('Options', wait=1.5); shot('options'); at(500, 1300, 1); shot('option_buy'); back(); back(); back(); back(); shot('leave'); tap('Save and leave', wait=2); tap('Scenarios and challenges', wait=1); shot('scenarios'); tap('Play', wait=2); shot('scenario_on')
alive()
log = sh('logcat', '-d', '-v', 'brief').stdout.decode('utf8', 'replace')
crash = [l for l in log.splitlines() if 'E/AndroidRuntime' in l or 'F DEBUG' in l or 'F/DEBUG' in l or '/PicoMarket' in l and l[0] in 'EF']
if crash: bad.append('crash or error in the log'); print('\n'.join(crash[:80]))
print('PROBLEMS:' if bad else 'NO PROBLEMS', *bad, sep='\n  ')
