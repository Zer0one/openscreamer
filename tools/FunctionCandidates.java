//Export function candidates from decoded instructions, masking only LE fixup
//sites and direct relative branch/call displacements. A match is not a proof of
//equivalence: callees and relocated data targets still need separate checking.
//usage: -postScript FunctionCandidates.java <LE-layout.json> <out.json>
//@category Screamer
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.*;
import ghidra.program.model.address.Address;
import ghidra.program.model.address.AddressRange;
import java.nio.file.*;
import java.security.MessageDigest;
import java.util.*;
import com.google.gson.*;
public class FunctionCandidates extends GhidraScript {
    String hex(byte[] bytes) {StringBuilder s=new StringBuilder();for(byte b:bytes)s.append(String.format("%02x",b&255));return s.toString();}
    public void run() throws Exception {
        String[] args=getScriptArgs();
        JsonObject layout=JsonParser.parseString(Files.readString(Path.of(args[0]))).getAsJsonObject();
        TreeSet<Long> fixups=new TreeSet<>();
        for(JsonElement e:layout.getAsJsonArray("fixup_sites"))fixups.add(e.getAsLong());
        List<Map<String,Object>> rows=new ArrayList<>();
        Listing listing=currentProgram.getListing();
        for(Function f:currentProgram.getFunctionManager().getFunctions(true)) {
            if(monitor.isCancelled())break;
            Map<String,Object> row=new LinkedHashMap<>();
            MessageDigest hash=MessageDigest.getInstance("SHA-256");
            List<String> calls=new ArrayList<>();List<Map<String,Object>> data=new ArrayList<>();
            List<String> branches=new ArrayList<>();
            List<Map<String,Object>> indirect=new ArrayList<>();
            List<String> externalJumps=new ArrayList<>();
            List<Map<String,String>> ranges=new ArrayList<>();
            for(AddressRange range:f.getBody().getAddressRanges()) {
                Map<String,String> span=new LinkedHashMap<>();
                span.put("start","0x"+Long.toHexString(range.getMinAddress().getOffset()));
                span.put("end","0x"+Long.toHexString(range.getMaxAddress().getOffset()));
                ranges.add(span);
            }
            int count=0,bytes=0;
            InstructionIterator it=listing.getInstructions(f.getBody(),true);
            while(it.hasNext()) {
                Instruction ins=it.next();byte[] b=ins.getBytes();
                long start=ins.getAddress().getOffset(),end=start+b.length;
                for(long fix:fixups.subSet(Math.max(0,start-3),true,end,false)) {
                    if(fix>=start && fix+4<=end) {
                        long target=Integer.toUnsignedLong(currentProgram.getMemory().getInt(toAddr(fix)));
                        Map<String,Object> ref=new LinkedHashMap<>();ref.put("at",start-f.getEntryPoint().getOffset());ref.put("target",String.format("0x%x",target));data.add(ref);
                    }
                    for(int k=0;k<4;k++)if(fix+k>=start&&fix+k<end)b[(int)(fix+k-start)]=0;
                }
                Address[] flows=ins.getFlows();
                if(ins.getFlowType().isComputed() &&
                   (ins.getFlowType().isCall() || ins.getFlowType().isJump())) {
                    Map<String,Object> site=new LinkedHashMap<>();
                    site.put("address","0x"+Long.toHexString(start));
                    site.put("kind",ins.getFlowType().isCall()?"call":"jump");
                    site.put("instruction",ins.toString());
                    List<String> targets=new ArrayList<>();
                    for(Address target:flows)targets.add("0x"+Long.toHexString(target.getOffset()));
                    site.put("analysis_targets",targets);
                    indirect.add(site);
                }
                if(ins.getFlowType().isCall())for(Address a:flows)calls.add("0x"+Long.toHexString(a.getOffset()));
                if(ins.getFlowType().isJump())for(Address a:flows) {
                    if(!f.getBody().contains(a))externalJumps.add("0x"+Long.toHexString(a.getOffset()));
                    String edge=(start-f.getEntryPoint().getOffset())+">"+(f.getBody().contains(a)?Long.toString(a.getOffset()-f.getEntryPoint().getOffset()):"external");
                    branches.add(edge);hash.update(edge.getBytes(java.nio.charset.StandardCharsets.US_ASCII));
                }
                if(flows.length>0 && (ins.getFlowType().isCall()||ins.getFlowType().isJump())) {
                    int op=b[0]&255;
                    int width=(op==0xe8||op==0xe9||(op==0x0f&&b.length>1&&(b[1]&255)>=0x80&&(b[1]&255)<=0x8f))?4:
                              (op==0xeb||(op>=0x70&&op<=0x7f)||(op>=0xe0&&op<=0xe3))?1:0;
                    for(int i=0;i<width;i++)b[b.length-1-i]=0;
                }
                hash.update(b);count++;bytes+=b.length;
            }
            row.put("entry","0x"+Long.toHexString(f.getEntryPoint().getOffset()));row.put("bytes",bytes);row.put("instructions",count);
            row.put("body_ranges",ranges);row.put("indirect_flows",indirect);row.put("external_jumps",externalJumps);
            row.put("candidate_sha256",hex(hash.digest()));row.put("calls",calls);row.put("branches",branches);row.put("relocated_operands",data);rows.add(row);
        }
        Files.writeString(Path.of(args[1]),new GsonBuilder().setPrettyPrinting().create().toJson(rows));
        println("Exported "+rows.size()+" decoded function candidates; semantic equivalence not claimed");
    }
}
