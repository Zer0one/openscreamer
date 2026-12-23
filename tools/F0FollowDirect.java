// Follow original x86 direct call/branch targets in the pinned game code object.
// Parameters: code start/end (exclusive), then known data start/end pairs.
//@category Screamer
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import java.util.HashSet;
import java.util.TreeSet;

public class F0FollowDirect extends GhidraScript {
    private boolean excluded(long address, String[] args) {
        for (int i = 2; i < args.length; i += 2) {
            if (Long.decode(args[i]) <= address && address < Long.decode(args[i + 1])) return true;
        }
        return false;
    }

    public void run() throws Exception {
        var args = getScriptArgs();
        long lo = Long.decode(args[0]), hi = Long.decode(args[1]);
        var considered = new HashSet<Address>();
        while (!monitor.isCancelled()) {
            var targets = new TreeSet<Address>();
            for (var f : currentProgram.getFunctionManager().getFunctions(true)) {
                for (var ins : currentProgram.getListing().getInstructions(f.getBody(),true)) {
                    var flow = ins.getFlowType();
                    if (flow.isComputed() || (!flow.isCall() && !flow.isJump())) continue;
                    var source = ins.getAddress().getOffset();
                    if (source < lo || source >= hi || ins.getMnemonicString().equals("CALLF")) continue;
                    if (excluded(source, args)) continue;
                    for (var addr : ins.getFlows()) {
                        long dest = addr.getOffset();
                        if (dest >= lo && dest < hi && !excluded(dest, args) && !considered.contains(addr)
                                && getFunctionContaining(addr)==null) targets.add(addr);
                    }
                }
            }
            if (targets.isEmpty()) break;
            for (var addr : targets) {
                considered.add(addr);
                if (getFunctionContaining(addr)!=null) continue;
                if (getInstructionAt(addr)==null) disassemble(addr);
                if (getInstructionAt(addr)==null || createFunction(addr,null)==null) {
                    println("Unowned direct target " + addr);
                } else {
                    println("Owned direct target " + addr);
                }
            }
        }
        println("Reviewed direct frontier: " + considered.size());
    }
}
