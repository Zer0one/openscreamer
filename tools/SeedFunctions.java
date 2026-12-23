// Seed explicitly reviewed function entries for a read-only analysis/export run.
// Usage: analyzeHeadless ... -readOnly -preScript SeedFunctions.java <entry> ...
//@category Screamer
import ghidra.app.script.GhidraScript;
public class SeedFunctions extends GhidraScript {
    public void run() throws Exception {
        for(String arg:getScriptArgs()) {
            var address=toAddr(Long.decode(arg));
            if(getFunctionAt(address)!=null)continue;
            if(getFunctionContaining(address)!=null)throw new Exception("Entry overlaps existing owner: "+arg);
            disassemble(address);
            if(createFunction(address,null)==null)throw new Exception("Cannot seed "+arg);
            println("Seeded reviewed entry "+arg);
        }
    }
}
