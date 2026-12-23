// Independently reproduce selected REA/Ghidra observations on the pinned PE image.
// @category OpenScreamer
import com.google.gson.Gson;
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileResults;
import ghidra.program.model.listing.Function;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.LinkedHashMap;

public class S4x4Reference extends GhidraScript {
    public void run() throws Exception {
        String[] args = getScriptArgs();
        if (args.length < 2) throw new IllegalArgumentException("output.json address...");
        DecompInterface decompiler = new DecompInterface();
        ArrayList<Object> records = new ArrayList<>();
        try {
            decompiler.openProgram(currentProgram);
            for (int i = 1; i < args.length; i++) {
                Function function = currentProgram.getFunctionManager()
                    .getFunctionContaining(toAddr(args[i]));
                if (function == null) throw new IllegalArgumentException(args[i]);
                DecompileResults result = decompiler.decompileFunction(function, 60, monitor);
                if (!result.decompileCompleted()) throw new IllegalStateException(result.getErrorMessage());
                LinkedHashMap<String, Object> row = new LinkedHashMap<>();
                row.put("entry", "0x" + function.getEntryPoint().toString().replaceFirst("^0+", ""));
                row.put("name", function.getName());
                row.put("pseudocode", result.getDecompiledFunction().getC());
                records.add(row);
            }
            Files.writeString(Path.of(args[0]), new Gson().toJson(records) + "\n");
        } finally {
            decompiler.dispose();
        }
    }
}
