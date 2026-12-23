// Decompile the existing function containing each observed instruction.
// Does not create functions or change analysis metadata.
//@category Screamer
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.DecompInterface;
import ghidra.program.model.listing.Function;
import java.util.HashSet;
public class DecompContaining extends GhidraScript {
    public void run() throws Exception {
        DecompInterface decompiler=new DecompInterface();
        decompiler.openProgram(currentProgram);
        HashSet<String> seen=new HashSet<>();
        try {
            for(String arg:getScriptArgs()) {
                Function function=getFunctionContaining(toAddr(Long.decode(arg)));
                if(function==null){println("NO OWNER "+arg);continue;}
                if(!seen.add(function.getEntryPoint().toString()))continue;
                println("OWNER "+arg+" "+function.getEntryPoint());
                var result=decompiler.decompileFunction(function,120,monitor);
                println(result.decompileCompleted()?result.getDecompiledFunction().getC():result.getErrorMessage());
            }
        } finally {decompiler.dispose();}
    }
}
