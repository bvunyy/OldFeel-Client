// Analysis-free version of DumpCamera: run with -noanalysis. Finds the camera / hurt / bob
// strings, scans the code for instructions that reference them, finds the enclosing function
// (x64: .pdata unwind table; x86: prologue/padding heuristic), disassembles and decompiles
// only those functions plus their direct callees, and walks RTTI vftables of camera classes.
// Usage: -noanalysis -postScript DumpCameraLite.java <outputDir>
//@category OldFeel

import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileResults;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.Instruction;
import ghidra.program.model.mem.Memory;
import ghidra.program.model.mem.MemoryBlock;
import ghidra.program.model.pcode.PcodeOp;
import ghidra.program.model.pcode.PcodeOpAST;

import java.io.File;
import java.io.FileWriter;
import java.io.PrintWriter;
import java.util.*;

public class DumpCameraLite extends GhidraScript {

    static final String[] TERMS = {
        "HurtTime", "hurt_time", "hurt_direction",
        "viewBobbing", "view_bobbing", "viewbobbing", "bobView",
        "camera_player_bob", "camera_bob", "camera_shake"
    };
    static final String[] CLASSES = {
        "ItemInHandRenderer", "GameRenderer", "LevelRendererPlayer", "LevelRendererCamera",
        "CameraComponent", "PlayerBob", "CameraBob", "CameraShake"
    };
    static final int MAX_FUNCS = 600, MAX_REFS = 20, MAX_CALLEES = 40;

    Memory mem;
    long base;
    boolean x64;
    int ptr;
    byte[] text, rdata;
    long textStart, rdataStart;
    long[] pdBegin, pdEnd, pdUnwind;
    final Map<Long, String> todo = new LinkedHashMap<>();
    PrintWriter idx;

    @Override
    public void run() throws Exception {
        String[] args = getScriptArgs();
        File out = new File(args.length > 0 ? args[0] : "oldfeel_out");
        out.mkdirs();
        idx = new PrintWriter(new FileWriter(new File(out, "index.txt")));

        mem = currentProgram.getMemory();
        base = currentProgram.getImageBase().getOffset();
        ptr = currentProgram.getDefaultPointerSize();
        x64 = ptr == 8;
        idx.println("Program " + currentProgram.getName() + " base 0x" + Long.toHexString(base) + (x64 ? " x64" : " x86"));

        MemoryBlock tb = mem.getBlock(".text");
        MemoryBlock rb = mem.getBlock(".rdata");
        textStart = tb.getStart().getOffset();
        text = new byte[(int) tb.getSize()];
        tb.getBytes(tb.getStart(), text);
        rdataStart = rb.getStart().getOffset();
        rdata = new byte[(int) rb.getSize()];
        int got = rb.getBytes(rb.getStart(), rdata);
        idx.println(".text 0x" + Long.toHexString(textStart) + " size 0x" + Integer.toHexString(text.length)
            + ", .rdata 0x" + Long.toHexString(rdataStart) + " size 0x" + Integer.toHexString(rdata.length) + " read 0x" + Integer.toHexString(got));
        for (MemoryBlock b : mem.getBlocks()) idx.println("  block " + b.getName() + " " + b.getStart() + " size 0x" + Long.toHexString(b.getSize()));
        if (x64) loadPdata();

        // 1. strings -> references -> enclosing functions
        Map<Long, String> strings = new LinkedHashMap<>(); // string start -> term
        for (String t : TERMS) for (long s : findStrings(t)) strings.putIfAbsent(s, t);
        // str:<term/term/...>:<tag>  more strings whose users (and their callees) get decompiled
        for (int a = 1; a < args.length; a++) {
            String[] p = args[a].split(":");
            if (p.length == 3 && p[0].equals("str"))
                for (String term : p[1].split("[/,]")) for (long s : findStrings(term)) strings.putIfAbsent(s, p[2] + "_" + term);
        }
        Map<Long, List<Long>> refs = x64 ? leaRefs(strings.keySet()) : absRefs(strings.keySet());
        for (Map.Entry<Long, String> e : strings.entrySet()) {
            long s = e.getKey();
            idx.println("STRING [" + e.getValue() + "] 0x" + Long.toHexString(s) + " \"" + readAscii(s, 160) + "\"");
            for (long r : refs.getOrDefault(s, List.of())) {
                long fs = funcStart(r);
                idx.println("    ref 0x" + Long.toHexString(r) + " -> function 0x" + Long.toHexString(fs));
                if (fs > 0) todo.putIfAbsent(fs, "str_" + e.getValue());
            }
        }

        // 2. RTTI vftables
        for (String c : CLASSES) rtti(c);

        // 3. field scans from the extra args: field:<hex disp>:<tag>, e.g. field:0x630:hurt
        for (int a = 1; a < args.length; a++) {
            String[] p = args[a].split(":");
            if (p.length == 3 && p[0].equals("field")) fieldScan(Long.decode(p[1]), p[2]);
            // consts:<v1/v2/...>:<minDistinct>:<tag>  functions loading at least minDistinct of these floats
            // ('/' not ',': the .bat launcher splits arguments on commas)
            if (p.length == 4 && p[0].equals("consts")) constScan(p[1].split("[/,]"), Integer.parseInt(p[2]), p[3]);
            // func:<addr/addr/...>:<tag>  decompile these function starts
            if (p.length == 3 && p[0].equals("func"))
                for (String s : p[1].split("[/,]")) todo.putIfAbsent(Long.decode(s), "fn_" + p[2]);
            // callers:<addr/addr/...>:<tag>  functions with a direct call (E8) or jump (E9) to these
            if (p.length == 3 && p[0].equals("callers")) {
                Set<Long> want = new HashSet<>();
                for (String s : p[1].split("[/,]")) want.add(Long.decode(s));
                for (int i = 0; i + 5 <= text.length; i++) {
                    int op = text[i] & 0xff;
                    if (op != 0xE8 && op != 0xE9) continue;
                    int rel = (text[i + 1] & 0xff) | (text[i + 2] & 0xff) << 8 | (text[i + 3] & 0xff) << 16 | (text[i + 4] & 0xff) << 24;
                    long target = textStart + i + 5 + rel;
                    if (!want.contains(target)) continue;
                    long fs = funcStart(textStart + i);
                    idx.println("CALLER of 0x" + Long.toHexString(target) + " at 0x" + Long.toHexString(textStart + i)
                        + (op == 0xE9 ? " (jmp)" : "") + " -> function 0x" + Long.toHexString(fs));
                    if (fs > 0) todo.putIfAbsent(fs, "caller_" + p[2]);
                }
            }
        }
        idx.println("Functions queued before callees: " + todo.size());

        // 4. decompile as a worklist; string users also queue their direct callees
        //    (taken from the decompiler's CALL ops, which works without auto-analysis)
        List<Long> order = new ArrayList<>(todo.keySet());
        Map<Long, String> tag = new HashMap<>(todo);
        DecompInterface dec = new DecompInterface();
        dec.openProgram(currentProgram);
        int done = 0;
        for (int i = 0; i < order.size() && done < MAX_FUNCS && !monitor.isCancelled(); i++) {
            long off = order.get(i);
            String t = tag.get(off);
            Function f = makeFunc(off);
            String name = t.replaceAll("[^A-Za-z0-9_]", "_") + "_" + Long.toHexString(off) + ".c";
            DecompileResults res = null;
            try (PrintWriter w = new PrintWriter(new FileWriter(new File(out, name)))) {
                if (f == null) { w.println("// could not create function at 0x" + Long.toHexString(off)); continue; }
                w.println("// " + f.getName() + " @ " + f.getEntryPoint() + "  (" + t + ")");
                res = dec.decompileFunction(f, 90, monitor);
                if (res != null && res.decompileCompleted()) w.println(res.getDecompiledFunction().getC());
                else w.println("// decompile failed: " + (res == null ? "null" : res.getErrorMessage()));
            }
            done++;
            if (t.startsWith("str_") && !t.endsWith("_callee") && res != null && res.getHighFunction() != null) {
                int n = 0;
                Iterator<PcodeOpAST> ops = res.getHighFunction().getPcodeOps();
                while (ops.hasNext() && n < MAX_CALLEES) {
                    PcodeOpAST op = ops.next();
                    if (op.getOpcode() != PcodeOp.CALL) continue;
                    long c = op.getInput(0).getAddress().getOffset();
                    if (inText(c) && !tag.containsKey(c)) { tag.put(c, t + "_callee"); order.add(c); n++; }
                }
            }
        }
        idx.println("Functions queued in total: " + order.size());
        dec.dispose();
        idx.println("Decompiled " + done + " function(s)");
        idx.close();
        println("DumpCameraLite: wrote " + done + " functions to " + out.getAbsolutePath());
    }

    // ---------- strings ----------
    List<Long> findStrings(String term) throws Exception {
        List<Long> found = new ArrayList<>();
        byte[] pat = term.getBytes("US-ASCII");
        Address a = mem.getMinAddress();
        while (a != null && found.size() < 60 && !monitor.isCancelled()) {
            a = mem.findBytes(a, pat, null, true, monitor);
            if (a == null) break;
            long s = a.getOffset();
            for (int i = 0; i < 256; i++) {
                int b = byteAt(s - 1);
                if (b < 0x20 || b > 0x7e) break;
                s--;
            }
            if (!found.contains(s)) found.add(s);
            try { a = a.add(1); } catch (Exception ex) { break; }
        }
        return found;
    }

    // x64: LEA r64, [rip+disp32]  (REX.W 8D modrm(mod=00,rm=101) disp32)
    Map<Long, List<Long>> leaRefs(Set<Long> targets) {
        Map<Long, List<Long>> m = new HashMap<>();
        for (int i = 0; i + 7 <= text.length; i++) {
            if (text[i + 1] != (byte) 0x8D || (text[i] & 0xF8) != 0x48 || (text[i + 2] & 0xC7) != 0x05) continue;
            long t = textStart + i + 7 + (int) le32(text, i + 3);
            if (targets.contains(t)) {
                List<Long> l = m.computeIfAbsent(t, k -> new ArrayList<>());
                if (l.size() < MAX_REFS) l.add(textStart + i);
            }
        }
        return m;
    }

    // x86: absolute 32-bit address appearing anywhere in the code (push imm32, mov r, imm32, ...)
    Map<Long, List<Long>> absRefs(Set<Long> targets) {
        Map<Long, List<Long>> m = new HashMap<>();
        long lo = Long.MAX_VALUE, hi = 0;
        for (long t : targets) { lo = Math.min(lo, t); hi = Math.max(hi, t); }
        for (int i = 0; i + 4 <= text.length; i++) {
            long v = le32(text, i);
            if (v < lo || v > hi || !targets.contains(v)) continue;
            List<Long> l = m.computeIfAbsent(v, k -> new ArrayList<>());
            if (l.size() < MAX_REFS) l.add(textStart + i);
        }
        return m;
    }

    // ---------- function starts ----------
    void loadPdata() throws Exception {
        MemoryBlock pb = mem.getBlock(".pdata");
        byte[] p = new byte[(int) pb.getSize()];
        pb.getBytes(pb.getStart(), p);
        int n = p.length / 12;
        pdBegin = new long[n]; pdEnd = new long[n]; pdUnwind = new long[n];
        int k = 0;
        for (int i = 0; i < n; i++) {
            long b = le32(p, i * 12);
            if (b == 0) continue;
            pdBegin[k] = b; pdEnd[k] = le32(p, i * 12 + 4); pdUnwind[k] = le32(p, i * 12 + 8);
            k++;
        }
        pdBegin = Arrays.copyOf(pdBegin, k); pdEnd = Arrays.copyOf(pdEnd, k); pdUnwind = Arrays.copyOf(pdUnwind, k);
    }

    long funcStart(long va) throws Exception {
        if (x64) {
            long rva = va - base;
            int lo = 0, hi = pdBegin.length - 1, hit = -1;
            while (lo <= hi) {
                int mid = (lo + hi) >>> 1;
                if (pdBegin[mid] <= rva) { hit = mid; lo = mid + 1; } else hi = mid - 1;
            }
            if (hit < 0 || rva >= pdEnd[hit]) return -1;
            long begin = pdBegin[hit], unwind = pdUnwind[hit];
            for (int k = 0; k < 16; k++) { // follow chained unwind info to the real function start
                byte[] h = new byte[4];
                mem.getBytes(toAddr(base + unwind), h);
                int flags = (h[0] & 0xFF) >> 3, cnt = h[2] & 0xFF;
                if ((flags & 4) == 0) break;
                byte[] c = new byte[12];
                mem.getBytes(toAddr(base + unwind + 4 + ((cnt + 1) & ~1) * 2L), c);
                begin = le32(c, 0);
                unwind = le32(c, 8);
            }
            return base + begin;
        }
        // x86: nearest "push ebp; mov ebp, esp" after padding/ret, else the byte after a CC CC run
        int i = (int) (va - textStart);
        for (int p = i; p > 2 && i - p < 0x20000; p--) {
            boolean prologue = p + 2 < text.length && (text[p] & 0xFF) == 0x55 && (text[p + 1] & 0xFF) == 0x8B && (text[p + 2] & 0xFF) == 0xEC;
            int prev = text[p - 1] & 0xFF;
            if (prologue && (prev == 0xCC || prev == 0xC3 || (p & 15) == 0)) return textStart + p;
            if (prev == 0xCC && (text[p - 2] & 0xFF) == 0xCC && (text[p] & 0xFF) != 0xCC) return textStart + p;
        }
        return -1;
    }

    Function makeFunc(long off) {
        Address a = toAddr(off);
        Function f = getFunctionAt(a);
        if (f != null) return f;
        if (getInstructionAt(a) == null) disassemble(a);
        return createFunction(a, null);
    }

    // ---------- field scan ----------
    // Functions that read [reg + disp32] and convert an int to float (cvtsi2ss) shortly after.
    void fieldScan(long disp, String tag) throws Exception {
        Map<Long, Integer> count = new LinkedHashMap<>();
        for (int i = 2; i + 4 <= text.length; i++) {
            if (le32(text, i) != disp) continue;
            int m1 = text[i - 1] & 0xFF, m2 = text[i - 2] & 0xFF;
            boolean direct = (m1 & 0xC0) == 0x80 && (m1 & 7) != 4; // modrm [reg+disp32]
            boolean sib = (m2 & 0xC7) == 0x84;                       // modrm [sib+disp32]
            if (!direct && !sib) continue;
            boolean cvt = false;
            for (int k = i + 4; k < i + 256 && k + 4 < text.length; k++) {
                int b0 = text[k] & 0xFF, b1 = text[k + 1] & 0xFF, b2 = text[k + 2] & 0xFF, b3 = text[k + 3] & 0xFF;
                if (b0 == 0xF3 && ((b1 == 0x0F && b2 == 0x2A) || ((b1 & 0xF0) == 0x40 && b2 == 0x0F && b3 == 0x2A))) { cvt = true; break; } // cvtsi2ss
                if (b0 == 0x0F && b1 == 0x5B) { cvt = true; break; }                                                                     // cvtdq2ps
            }
            if (!cvt) continue;
            long fs = funcStart(textStart + i);
            if (fs > 0) count.merge(fs, 1, Integer::sum);
            else idx.println("    field hit 0x" + Long.toHexString(textStart + i) + " (no function start found)");
        }
        idx.println("FIELD " + tag + " disp 0x" + Long.toHexString(disp) + ": " + count.size() + " candidate function(s)");
        int n = 0;
        for (Map.Entry<Long, Integer> e : count.entrySet()) {
            if (n++ >= 300) break;
            idx.println("    0x" + Long.toHexString(e.getKey()) + " (" + e.getValue() + " hit(s))");
            todo.putIfAbsent(e.getKey(), "fld_" + tag);
        }
    }

    // ---------- constant scan (x64 RIP-relative loads) ----------
    void constScan(String[] values, int minDistinct, String tag) throws Exception {
        if (!x64) { idx.println("CONSTS: x64 only"); return; }
        float[] want = new float[values.length];
        for (int i = 0; i < values.length; i++) want[i] = Float.parseFloat(values[i]);
        Map<Long, Integer> addrToIdx = new HashMap<>();
        for (int p = 0; p + 4 <= rdata.length; p += 4) {
            float f = Float.intBitsToFloat((int) le32(rdata, p));
            for (int k = 0; k < want.length; k++)
                if (Math.abs(f - want[k]) <= 2e-6f * Math.abs(want[k])) addrToIdx.put(rdataStart + p, k);
        }
        idx.println("CONSTS " + tag + ": " + addrToIdx.size() + " constant slot(s) in .rdata");
        long rEnd = rdataStart + rdata.length;
        Map<Long, Set<Integer>> perFunc = new HashMap<>();
        for (int i = 0; i + 4 <= text.length; i++) {
            long t = textStart + i + 4 + (int) le32(text, i);
            if (t < rdataStart || t >= rEnd || (t & 3) != 0) continue;
            Integer k = addrToIdx.get(t);
            if (k == null) continue;
            long fs = funcStart(textStart + i);
            if (fs > 0) perFunc.computeIfAbsent(fs, x -> new TreeSet<>()).add(k);
        }
        List<Map.Entry<Long, Set<Integer>>> hits = new ArrayList<>();
        for (Map.Entry<Long, Set<Integer>> e : perFunc.entrySet()) if (e.getValue().size() >= minDistinct) hits.add(e);
        hits.sort((x, y) -> y.getValue().size() - x.getValue().size());
        idx.println("CONSTS " + tag + ": " + hits.size() + " function(s) with >= " + minDistinct + " of " + Arrays.toString(want));
        int n = 0;
        for (Map.Entry<Long, Set<Integer>> e : hits) {
            if (n++ >= 100) break;
            StringBuilder sb = new StringBuilder();
            for (int k : e.getValue()) sb.append(want[k]).append(' ');
            idx.println("    0x" + Long.toHexString(e.getKey()) + " : " + sb);
            todo.putIfAbsent(e.getKey(), "const_" + tag);
        }
    }

    // ---------- RTTI ----------
    void rtti(String cls) throws Exception {
        List<Long> names = findStrings(".?AV" + cls + "@@");
        idx.println("RTTI " + cls + ": " + names.size() + " name match(es)");
        for (long s : names) {
            String got = readAscii(s, 200);
            if (!got.equals(".?AV" + cls + "@@")) { idx.println("    skip 0x" + Long.toHexString(s) + " \"" + got + "\""); continue; }
            long td = s - 2L * ptr; // TypeDescriptor: pVFTable, spare, name
            long tdRef = x64 ? td - base : td;
            idx.println("    TypeDescriptor 0x" + Long.toHexString(td) + " ref value 0x" + Long.toHexString(tdRef));
            for (int p = 12; p + 4 <= rdata.length; p += 4) {
                if (le32(rdata, p) != tdRef) continue;
                long sig = le32(rdata, p - 12);
                idx.println("    td ref in .rdata at 0x" + Long.toHexString(rdataStart + p) + " sig " + sig);
                if (sig != (x64 ? 1 : 0)) continue;
                long col = rdataStart + p - 12;
                // the vftable (preceded by a pointer to its COL) may live in .rdata or .data
                for (String bn : new String[] { ".rdata", ".data" }) {
                    MemoryBlock blk = mem.getBlock(bn);
                    if (blk == null) continue;
                    byte[] d = new byte[(int) blk.getSize()];
                    blk.getBytes(blk.getStart(), d);
                    long ds = blk.getStart().getOffset();
                    for (int q = 0; q + ptr <= d.length; q += ptr) {
                        long v = ptr == 8 ? le64(d, q) : le32(d, q);
                        if (v != col) continue;
                        long vft = ds + q + ptr;
                        idx.println("VFTABLE " + cls + " @ 0x" + Long.toHexString(vft) + " in " + bn + " (COL 0x" + Long.toHexString(col) + ")");
                        for (int i = 0; i < 128; i++) {
                            int o = q + ptr + i * ptr;
                            if (o + ptr > d.length) break;
                            long fn = ptr == 8 ? le64(d, o) : le32(d, o);
                            if (!inText(fn)) break;
                            idx.println("    [" + i + "] 0x" + Long.toHexString(fn));
                            todo.putIfAbsent(fn, "vt_" + cls + "_" + i);
                        }
                    }
                }
            }
        }
    }

    // ---------- helpers ----------
    boolean inText(long va) { return va >= textStart && va < textStart + text.length; }

    int byteAt(long va) {
        try { return mem.getByte(toAddr(va)) & 0xFF; } catch (Exception e) { return 0; }
    }

    String readAscii(long va, int max) {
        StringBuilder sb = new StringBuilder();
        for (int i = 0; i < max; i++) {
            int b = byteAt(va + i);
            if (b < 0x20 || b > 0x7e) break;
            sb.append((char) b);
        }
        return sb.toString();
    }

    static long le32(byte[] b, int i) {
        return (b[i] & 0xFFL) | ((b[i + 1] & 0xFFL) << 8) | ((b[i + 2] & 0xFFL) << 16) | ((b[i + 3] & 0xFFL) << 24);
    }

    static long le64(byte[] b, int i) {
        return le32(b, i) | (le32(b, i + 4) << 32);
    }
}
