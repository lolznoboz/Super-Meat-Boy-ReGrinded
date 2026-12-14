// Writes every function in the current program as CSV:
// address,name,size_bytes,namespace,calling_convention
// Run from Ghidra's Script Manager with SuperMeatBoy.exe open.
//@category SMB
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.Function;

import java.io.File;
import java.io.PrintWriter;

public class ExportFunctions extends GhidraScript {
    @Override
    public void run() throws Exception {
        File out = askFile("Save function list as CSV", "Save");
        try (PrintWriter w = new PrintWriter(out, "UTF-8")) {
            w.println("address,name,size_bytes,namespace,calling_convention");
            for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
                w.printf("%s,\"%s\",%d,\"%s\",%s%n", f.getEntryPoint(), f.getName(),
                        f.getBody().getNumAddresses(), f.getParentNamespace().getName(true),
                        f.getCallingConventionName());
            }
        }
        println("Wrote " + out);
    }
}
