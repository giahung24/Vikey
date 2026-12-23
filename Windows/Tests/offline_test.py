"""The Windows app never opens a network connection and never keeps the keys typed (D80). check.ps1 runs it."""
import pathlib, re, sys
root = pathlib.Path(__file__).resolve().parents[1] / 'App'
banned = {
    'network API': r'winhttp|wininet|ws2_32|winsock|URLDownloadTo|InternetOpen|WSAStartup|IXMLHTTPRequest|MsXml2|WebView2',
    'updater': r'appcast|AutoUpdate|installPending',
    'key log': r'TypingLogKeys|\\"keys\\"',
}
bad = 0
for f in sorted(root.rglob('*')):
    if f.suffix not in ('.cpp', '.h', '.c', '.txt', '.rc'): continue
    for n, line in enumerate(f.read_text(encoding='utf-8').splitlines(), 1):
        for what, pattern in banned.items():
            if re.search(pattern, line, re.I): print(f'FAIL {what}: {f.name}:{n}: {line.strip()[:120]}'); bad += 1
links = (root / 'CMakeLists.txt').read_text(encoding='utf-8')
if 'DEPENDENTLOADFLAG:0x800' not in links: print('FAIL DLLs may load from the folder Vikey.exe runs in'); bad += 1
print('offline: ok' if not bad else f'{bad} offline checks failed'); sys.exit(bool(bad))
