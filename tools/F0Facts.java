// Inventory decoded code, not a semantic-equivalence certificate.
// Run after FunctionCandidates in a private, disposable analysis project.
//@category Screamer
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import java.nio.file.*;
import java.util.*;
import com.google.gson.*;
public class F0Facts extends GhidraScript {
    String hex(long x) { return "0x"+Long.toHexString(x); }
    public void run() throws Exception {
        var listing=currentProgram.getListing();
        List<Object> functions=new ArrayList<>(), unowned=new ArrayList<>();
        for(Function f:currentProgram.getFunctionManager().getFunctions(true)) {
            Map<String,Object> row=new LinkedHashMap<>();
            row.put("entry",hex(f.getEntryPoint().getOffset())); row.put("name",f.getName());
            List<Object> insns=new ArrayList<>();
            for(Instruction ins:listing.getInstructions(f.getBody(),true)) {
                Map<String,Object> i=new LinkedHashMap<>();
                i.put("at",hex(ins.getAddress().getOffset())); i.put("length",ins.getLength());
                i.put("text",ins.toString()); i.put("flow",ins.getFlowType().toString());
                List<Object> refs=new ArrayList<>();
                for(Reference ref:ins.getReferencesFrom()) {
                    refs.add(Map.of("target",hex(ref.getToAddress().getOffset()),"type",ref.getReferenceType().toString()));
                }
                i.put("references",refs); insns.add(i);
            }
            row.put("instructions",insns); functions.add(row);
        }
        for(Instruction i:listing.getInstructions(true)) {
            if(getFunctionContaining(i.getAddress())==null)
                unowned.add(Map.of("at",hex(i.getAddress().getOffset()),"length",i.getLength(),"text",i.toString()));
        }
        Files.writeString(Path.of(getScriptArgs()[0]),new GsonBuilder().setPrettyPrinting().create().toJson(
            Map.of("program",currentProgram.getName(),"functions",functions,"unowned_instructions",unowned)));
        println("F0 exported "+functions.size()+" functions and "+unowned.size()+" unowned instructions");
    }
}
