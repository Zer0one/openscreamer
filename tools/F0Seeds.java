// Reproduce the same documented seed policy for each private analysis image.
//@category Screamer
import ghidra.app.script.GhidraScript;
import java.nio.file.*;
import com.google.gson.*;
public class F0Seeds extends GhidraScript {
    public void run() throws Exception {
        JsonArray rows=JsonParser.parseString(Files.readString(Path.of(getScriptArgs()[0]))).getAsJsonArray();
        for(JsonElement e:rows) {
            var a=toAddr(Long.decode(e.getAsJsonObject().get("entry").getAsString()));
            if(getFunctionAt(a)!=null)continue;
            if(getFunctionContaining(a)!=null){println("SEED_OVERLAP "+a);continue;}
            disassemble(a);
            if(createFunction(a,null)==null)println("SEED_FAILED "+a);
        }
    }
}
