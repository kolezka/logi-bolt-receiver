// Ghidra headless post-script for a raw Cortex-M image imported at base 0x0.
// Args: <output directory>
//
// The vector table is typed as 32-bit data. Each vector value with bit 0 set
// becomes a function at its address, which puts Ghidra in Thumb mode there.
// Every function is then decompiled to one C file, and a function list is
// written next to them.
// @category Bolt
import ghidra.app.cmd.disassemble.DisassembleCommand;
import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileOptions;
import ghidra.app.decompiler.DecompileResults;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.data.DWordDataType;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.FunctionIterator;
import ghidra.program.model.listing.Instruction;
import ghidra.program.model.mem.Memory;
import ghidra.util.task.ConsoleTaskMonitor;

import java.io.File;
import java.io.FileWriter;
import java.io.PrintWriter;

public class ghidra_bolt_post extends GhidraScript {
    @Override
    public void run() throws Exception {
        String[] args = getScriptArgs();
        File dir = new File(args.length > 0 ? args[0] : "/output/ghidra");
        dir.mkdirs();

        Address base = currentProgram.getImageBase();
        Memory mem = currentProgram.getMemory();
        long low = base.getOffset();

        // Vector table: 64 words at image offset 0.
        PrintWriter vectors = new PrintWriter(new File(dir, "vectors.txt"));
        long[] values = new long[64];
        for (int i = 0; i < 64; i++) {
            values[i] = mem.getLong(base.add(i * 4L)) & 0xFFFFFFFFL;
            vectors.printf("%02x %08x%n", i * 4, values[i]);
            clearListing(base.add(i * 4L), base.add(i * 4L + 3L));
            createData(base.add(i * 4L), DWordDataType.dataType);
        }
        vectors.close();

        // Handler addresses carry the Thumb bit.
        int seeded = 0;
        for (int i = 1; i < 64; i++) {
            long value = values[i];
            if ((value & 1L) == 0L || value - low >= 0x20000L) {
                continue;
            }
            Address entry = base.add(value & ~1L);
            disassemble(entry);
            Function function = getFunctionAt(entry);
            if (function == null) {
                function = createFunction(entry, null);
            }
            if (function != null) {
                seeded++;
            }
        }
        println("BOLT seeded functions: " + seeded);

        FunctionIterator it = currentProgram.getFunctionManager().getFunctions(true);
        DecompInterface decompiler = new DecompInterface();
        DecompileOptions options = new DecompileOptions();
        decompiler.setOptions(options);
        decompiler.openProgram(currentProgram);
        ConsoleTaskMonitor monitor = new ConsoleTaskMonitor();

        PrintWriter index = new PrintWriter(new File(dir, "functions.txt"));
        int total = 0;
        int decompiled = 0;
        int failed = 0;
        while (it.hasNext()) {
            Function function = it.next();
            total++;
            long offset = function.getEntryPoint().getOffset() - low;
            index.printf("%06x %s %d%n", offset, function.getName(), function.getBody().getNumAddresses());
            DecompileResults result = decompiler.decompileFunction(function, 60, monitor);
            if (result.decompileCompleted()) {
                PrintWriter out = new PrintWriter(new File(dir, String.format("fn_%06x.c", offset)));
                out.println(result.getDecompiledFunction().getC());
                out.close();
                decompiled++;
            } else {
                failed++;
            }
        }
        index.close();
        decompiler.dispose();
        println("BOLT functions: " + total + ", decompiled: " + decompiled + ", failed: " + failed);
    }
}
