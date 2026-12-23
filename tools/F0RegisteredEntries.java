// Account for entries from callback records and material tables without splitting shared tails.
//@category Screamer
import ghidra.app.script.GhidraScript;

public class F0RegisteredEntries extends GhidraScript {
    @Override
    public void run() throws Exception {
        for (String arg : getScriptArgs()) {
            var address = toAddr(Long.decode(arg));
            var owner = getFunctionContaining(address);
            if (owner != null) {
                println("F0 owner " + address + " " + owner.getEntryPoint());
                continue;
            }
            if (getInstructionAt(address) == null) disassemble(address);
            if (getInstructionAt(address) == null) {
                println("F0 undecoded " + address);
                continue;
            }
            var function = createFunction(address, null);
            if (function == null) {
                println("F0 unowned " + address);
            } else {
                println("F0 created " + address);
            }
        }
    }
}
