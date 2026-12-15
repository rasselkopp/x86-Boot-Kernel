#!/usr/bin/env python3
"""
Prueft kernel/isr.asm gegen kernel/interrupts.h, ohne zu assemblieren:
  1. Reihenfolge der PUSHes in isr_common == Feldreihenfolge von struct interrupt_frame
  2. POPs sind die exakte Umkehrung
  3. 'add rsp, 16' entfernt genau Vektor + Fehlercode
  4. ISR_ERR nur fuer Vektoren, bei denen die CPU einen Fehlercode pusht
  5. jeder Stub 0..31 existiert genau einmal, die Tabelle zeigt in Reihenfolge darauf
Aufruf:  python3 tests/check_isr_layout.py <Pfad zu frame_layout-Binary> kernel/isr.asm
"""
import re, subprocess, sys

binary, asm = sys.argv[1], sys.argv[2]
offs = {}
for line in subprocess.check_output([binary], text=True).splitlines():
    k, v = line.split(); offs[k] = int(v)
size = offs.pop("SIZE")

text = open(asm).read()
body = text.split("isr_common:")[1]
common = body.split("section .rodata")[0]

pushes = re.findall(r"^\s+push\s+(r\w+)\s*$", common, re.M)
pops   = re.findall(r"^\s+pop\s+(r\w+)\s*$", common, re.M)
ok = True
def fail(msg):
    global ok; ok = False; print("FEHLER:", msg)

# 1. Erster Push liegt am hoechsten Platz der Register (rax bei 112), letzter am niedrigsten (r15 bei 0)
if len(pushes) != 15: fail("erwartet 15 Pushes, gefunden %d" % len(pushes))
for i, r in enumerate(pushes):
    expect = (len(pushes) - 1 - i) * 8
    if offs.get(r) != expect:
        fail("push %s an Position %d -> Offset %d, struct sagt %s" % (r, i, expect, offs.get(r)))
# 2. Pops = Umkehrung
if pops != pushes[::-1]: fail("pop-Reihenfolge ist nicht die Umkehrung der push-Reihenfolge")
# 3. Vektor + Fehlercode
if "add  rsp, 16" not in common: fail("'add rsp, 16' fehlt")
if offs["vector"] != 15 * 8 or offs["error_code"] != 16 * 8: fail("vector/error_code stehen nicht direkt hinter den Registern")
if offs["rip"] != 17 * 8 or offs["ss"] != 21 * 8: fail("CPU-Frame liegt nicht hinter dem Fehlercode")
if size != 22 * 8: fail("Frame-Groesse %d != 176" % size)

# 4. Fehlercode-Vektoren laut SDM Vol. 3A, Tabelle 6-1: #DF(8) #TS(10) #NP(11) #SS(12) #GP(13) #PF(14) #AC(17) #CP(21) #VC(29) #SX(30)
want_err = {8, 10, 11, 12, 13, 14, 17, 21, 29, 30}
got_err, got_all = set(), []
for m in re.finditer(r"^(ISR_ERR|ISR_NOERR)\s+(\d+)", text, re.M):
    v = int(m.group(2)); got_all.append(v)
    if m.group(1) == "ISR_ERR": got_err.add(v)
if got_err != want_err: fail("ISR_ERR-Vektoren %s != %s" % (sorted(got_err), sorted(want_err)))
if sorted(got_all) != list(range(32)): fail("Stubs sind nicht genau 0..31")

# 5. Tabelle
table = re.findall(r"^\s+dq\s+isr_stub_(\d+)\s*$", text, re.M)
if [int(x) for x in table] != list(range(32)): fail("isr_stub_table nicht 0..31 in Reihenfolge")

print("isr.asm <-> interrupts.h: " + ("OK" if ok else "FEHLER"))
sys.exit(0 if ok else 1)
