// Export decoded references to a state variable for callback/ownership audits.
// usage: -postScript ReferenceSites.java <address> <out.json>
//@category Screamer
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import ghidra.program.model.pcode.*;
import java.nio.file.*;
import java.util.*;
import com.google.gson.GsonBuilder;
public class ReferenceSites extends GhidraScript {
    public void run() throws Exception {
        String[] args=getScriptArgs();
        Map<String,Map<String,Object>> rows=new LinkedHashMap<>();
        var target=toAddr(Long.decode(args[0]));
        var references=currentProgram.getReferenceManager().getReferencesTo(target);
        while(references.hasNext()) {
            Reference reference=references.next();
            var address=reference.getFromAddress();
            Instruction instruction=getInstructionAt(address);
            Function owner=getFunctionContaining(address);
            Map<String,Object> row=new LinkedHashMap<>();
            row.put("address","0x"+Long.toHexString(address.getOffset()));
            row.put("owner",owner==null?null:"0x"+Long.toHexString(owner.getEntryPoint().getOffset()));
            row.put("reference_type",reference.getReferenceType().toString());
            row.put("instruction",instruction==null?null:instruction.toString());
            row.put("analysis_reference",true);
            rows.put(address.toString(),row);
        }
        // Constant-memory accesses can lack an analysis xref. Inspect decoded
        // p-code too; indirect addresses still require separate dataflow review.
        for(Instruction instruction:currentProgram.getListing().getInstructions(true)) {
            boolean read=false,write=false;
            for(PcodeOp op:instruction.getPcode()) {
                Varnode output=op.getOutput();
                if(output!=null && output.isAddress() && output.getAddress().equals(target))write=true;
                for(Varnode input:op.getInputs())
                    if(input.isAddress() && input.getAddress().equals(target))read=true;
                if((op.getOpcode()==PcodeOp.LOAD || op.getOpcode()==PcodeOp.STORE) &&
                   op.getInput(1).isConstant() && op.getInput(1).getOffset()==target.getOffset()) {
                    if(op.getOpcode()==PcodeOp.LOAD)read=true;else write=true;
                }
            }
            if(!read && !write)continue;
            var address=instruction.getAddress();
            Function owner=getFunctionContaining(address);
            Map<String,Object> row=rows.computeIfAbsent(address.toString(),key->new LinkedHashMap<>());
            row.put("address","0x"+Long.toHexString(address.getOffset()));
            row.put("owner",owner==null?null:"0x"+Long.toHexString(owner.getEntryPoint().getOffset()));
            row.put("reference_type",write?(read?"READ_WRITE":"WRITE"):"READ");
            row.put("instruction",instruction.toString());
            row.put("decoded_access",true);
        }
        Files.writeString(Path.of(args[1]),new GsonBuilder().setPrettyPrinting().create().toJson(rows.values()));
        println("Exported "+rows.size()+" decoded reference sites");
    }
}
