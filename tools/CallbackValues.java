// Resolve explicit callback writes in decompiler SSA; unknown flow stays unknown.
// Usage: -postScript CallbackValues.java <state address> <ReferenceSites.json> <out.json>
//@category Screamer
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.DecompInterface;
import ghidra.program.model.pcode.*;
import ghidra.program.model.listing.Function;
import java.nio.file.*;
import java.util.*;
import com.google.gson.*;
public class CallbackValues extends GhidraScript {
    static class Values {
        Set<Long> constants=new TreeSet<>(); boolean unknown=false;
    }
    Values values(Varnode node,Set<Varnode> path,int depth) {
        Values result=new Values();
        if(node==null || depth>32 || !path.add(node)){result.unknown=true;return result;}
        if(node.isConstant())result.constants.add(node.getOffset());
        else {
            PcodeOp def=node.getDef();
            if(def==null)result.unknown=true;
            else if(def.getOpcode()==PcodeOp.COPY || def.getOpcode()==PcodeOp.CAST ||
                    def.getOpcode()==PcodeOp.INT_ZEXT || def.getOpcode()==PcodeOp.INT_SEXT) {
                // Callback pointers have native width. Narrow extension needs separate review.
                if(def.getInput(0).getSize()!=node.getSize())result.unknown=true;
                else result=values(def.getInput(0),path,depth+1);
            } else if(def.getOpcode()==PcodeOp.MULTIEQUAL) {
                for(Varnode in:def.getInputs()) {
                    Values branch=values(in,new HashSet<>(path),depth+1);
                    result.constants.addAll(branch.constants);result.unknown|=branch.unknown;
                }
            } else if(def.getOpcode()==PcodeOp.PTRSUB || def.getOpcode()==PcodeOp.INT_ADD) {
                Values a=values(def.getInput(0),new HashSet<>(path),depth+1);
                Values b=values(def.getInput(1),new HashSet<>(path),depth+1);
                result.unknown=a.unknown||b.unknown;
                for(long x:a.constants)for(long y:b.constants)result.constants.add((x+y)&0xffffffffL);
            } else result.unknown=true;
        }
        path.remove(node);return result;
    }
    public void run() throws Exception {
        String[] args=getScriptArgs();long state=Long.decode(args[0]);
        JsonArray refs=JsonParser.parseString(Files.readString(Path.of(args[1]))).getAsJsonArray();
        Set<Long> owners=new TreeSet<>(),writes=new TreeSet<>();
        for(JsonElement element:refs){JsonObject r=element.getAsJsonObject();if(r.get("reference_type").getAsString().contains("WRITE")) {
            writes.add(Long.decode(r.get("address").getAsString()));
            if(r.has("owner") && !r.get("owner").isJsonNull())owners.add(Long.decode(r.get("owner").getAsString()));
        }}
        List<Map<String,Object>> rows=new ArrayList<>();DecompInterface decompiler=new DecompInterface();decompiler.openProgram(currentProgram);
        try {
            for(long entry:owners) {
                Function function=getFunctionAt(toAddr(entry));
                if(function==null) {
                    // ReferenceSites may come from a prior read-only run with
                    // manually seeded callbacks. Recreate that entry locally;
                    // run this exporter with analyzeHeadless -readOnly.
                    disassemble(toAddr(entry));function=createFunction(toAddr(entry),null);
                }
                if(function==null)throw new Exception("Missing owner "+entry);
                var result=decompiler.decompileFunction(function,120,monitor);
                if(!result.decompileCompleted())throw new Exception(result.getErrorMessage());
                var operations=result.getHighFunction().getPcodeOps();
                while(operations.hasNext()) {
                    PcodeOp op=operations.next();Varnode output=op.getOutput(),value=null;
                    if(output!=null && output.isAddress() && output.getOffset()==state && op.getOpcode()!=PcodeOp.INDIRECT && op.getOpcode()!=PcodeOp.MULTIEQUAL) {
                        if(op.getOpcode()==PcodeOp.COPY)value=op.getInput(0);else value=output;
                    } else if(op.getOpcode()==PcodeOp.STORE && op.getInput(1).isConstant() && op.getInput(1).getOffset()==state)value=op.getInput(2);
                    if(value==null)continue;
                    Values targets=values(value,new HashSet<>(),0);Map<String,Object> row=new LinkedHashMap<>();
                    row.put("owner","0x"+Long.toHexString(entry));row.put("address","0x"+Long.toHexString(op.getSeqnum().getTarget().getOffset()));
                    row.put("decoded_write",writes.contains(op.getSeqnum().getTarget().getOffset()));
                    row.put("operation",op.getMnemonic());List<String> names=new ArrayList<>();for(long target:targets.constants)names.add("0x"+Long.toHexString(target));
                    row.put("targets",names);row.put("unresolved",targets.unknown);row.put("value",value.toString());rows.add(row);
                }
            }
        } finally {decompiler.dispose();}
        Files.writeString(Path.of(args[2]),new GsonBuilder().setPrettyPrinting().create().toJson(rows));
        println("Exported "+rows.size()+" SSA assignments; only decoded_write rows correspond to known machine stores. Aliases require separate review");
    }
}
