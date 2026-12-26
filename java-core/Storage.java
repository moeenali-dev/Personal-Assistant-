import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.*;
import java.util.ArrayList;
import java.util.List;
import java.util.regex.*;

/** Reads and writes tasks.json (one task per line). No external libraries. */
public class Storage {
    private final Path file;

    // Matches  "key": "text"   or   "key": 12 / true
    private static final Pattern FIELD =
            Pattern.compile("\"(\\w+)\": (?:\"((?:\\\\.|[^\"\\\\])*)\"|(\\w+))");

    Storage(Path file) {
        this.file = file;
    }

    void save(List<Task> tasks) throws IOException {
        StringBuilder sb = new StringBuilder("[\n");
        for (int i = 0; i < tasks.size(); i++) {
            Task t = tasks.get(i);
            sb.append("  {\"id\": ").append(t.id)
              .append(", \"title\": ").append(quote(t.title))
              .append(", \"done\": ").append(t.done)
              .append(", \"tag\": ").append(quote(t.tag))
              .append(", \"dueDate\": ").append(quote(t.dueDate))
              .append(", \"notes\": ").append(quote(t.notes))
              .append(", \"deleted\": ").append(t.deleted)
              .append("}").append(i < tasks.size() - 1 ? ",\n" : "\n");
        }
        sb.append("]\n");

        // Write a temp file first, then swap it in, so a crash
        // halfway does not destroy the old file.
        if (file.getParent() != null) Files.createDirectories(file.getParent());
        Path temp = file.resolveSibling(file.getFileName() + ".tmp");
        Files.writeString(temp, sb.toString(), StandardCharsets.UTF_8);
        Files.move(temp, file, StandardCopyOption.REPLACE_EXISTING);
    }

    List<Task> load() throws IOException {
        List<Task> tasks = new ArrayList<>();
        if (!Files.exists(file)) return tasks;
        Path backup = file.resolveSibling("tasks.before-v2.json");
        if (!Files.exists(backup)) Files.copy(file, backup);

        for (String line : Files.readAllLines(file, StandardCharsets.UTF_8)) {
            line = line.trim();
            if (line.isEmpty() || line.equals("[") || line.equals("]") || line.equals("[]")) continue;

            Task t = new Task();
            Matcher m = FIELD.matcher(line);
            while (m.find()) {
                String value = m.group(2) != null ? unescape(m.group(2)) : m.group(3);
                switch (m.group(1)) {
                    case "id": t.id = Integer.parseInt(value); break;
                    case "title": t.title = value; break;
                    case "done": t.done = Boolean.parseBoolean(value); break;
                    case "tag": t.tag = value; break;
                    case "dueDate": t.dueDate = value; break;
                    case "notes": t.notes = value; break;
                    case "deleted": t.deleted = Boolean.parseBoolean(value); break;
                }
            }
            // Stop here, so a damaged file is never overwritten
            if (t.id == 0) throw new IOException(file + " is damaged near: " + line);
            tasks.add(t);
        }
        return tasks;
    }

    // Put a backslash before " and \ , and turn new lines into \n
    private static String quote(String s) {
        return "\"" + s.replace("\\", "\\\\").replace("\"", "\\\"")
                .replace("\r", "").replace("\n", "\\n") + "\"";
    }

    private static String unescape(String s) {
        StringBuilder out = new StringBuilder();
        for (int i = 0; i < s.length(); i++) {
            char c = s.charAt(i);
            if (c == '\\') {
                c = s.charAt(++i);
                if (c == 'n') c = '\n';
            }
            out.append(c);
        }
        return out.toString();
    }
}
