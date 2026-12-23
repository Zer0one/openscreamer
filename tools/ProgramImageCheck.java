// Verify that the bytes in a Ghidra program still match the pinned flat image.
// usage: -postScript ProgramImageCheck.java <flat-image> <out.json>
//@category Screamer
import ghidra.app.script.GhidraScript;
import java.nio.file.*;
import java.security.MessageDigest;
import java.util.*;
import com.google.gson.GsonBuilder;
public class ProgramImageCheck extends GhidraScript {
    String hex(byte[] bytes) {
        StringBuilder text=new StringBuilder();
        for(byte value:bytes)text.append(String.format("%02x",value&255));
        return text.toString();
    }
    public void run() throws Exception {
        String[] args=getScriptArgs();
        byte[] expected=Files.readAllBytes(Path.of(args[0]));
        byte[] actual=new byte[expected.length];
        int read=currentProgram.getMemory().getBytes(toAddr(0),actual);
        List<String> examples=new ArrayList<>();int differences=0;
        for(int i=0;i<expected.length;i++)if(expected[i]!=actual[i]) {
            differences++;if(examples.size()<16)examples.add("0x"+Integer.toHexString(i));
        }
        Map<String,Object> report=new LinkedHashMap<>();
        report.put("program",currentProgram.getName());
        report.put("bytes_read",read);report.put("image_bytes",expected.length);
        report.put("different_bytes",differences);report.put("first_differences",examples);
        report.put("file_sha256",hex(MessageDigest.getInstance("SHA-256").digest(expected)));
        report.put("program_sha256",hex(MessageDigest.getInstance("SHA-256").digest(actual)));
        report.put("passed",read==expected.length && differences==0);
        Files.writeString(Path.of(args[1]),new GsonBuilder().setPrettyPrinting().create().toJson(report));
        println("Program image match: "+report.get("passed")+"; differences="+differences);
    }
}
