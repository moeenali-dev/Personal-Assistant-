import java.io.*;
import java.net.*;
import java.nio.charset.StandardCharsets;
import java.nio.file.Path;

/** The bridge: waits for one-line commands from this computer only. */
public class Main {
    static final int PORT = 5050;

    public static void main(String[] args) throws IOException {
        TaskManager manager = new TaskManager(new Storage(Path.of("data", "tasks.json")));

        // 127.0.0.1 means only programs on YOUR laptop can connect
        try (ServerSocket server = new ServerSocket(PORT, 50, InetAddress.getByName("127.0.0.1"))) {
            System.out.println("Java core listening on 127.0.0.1:" + PORT);
            while (true) {
                try (Socket client = server.accept()) {
                    client.setSoTimeout(2000); // don't wait forever
                    BufferedReader in = new BufferedReader(
                            new InputStreamReader(client.getInputStream(), StandardCharsets.UTF_8));
                    PrintWriter out = new PrintWriter(
                            new OutputStreamWriter(client.getOutputStream(), StandardCharsets.UTF_8));
                    String line = in.readLine();
                    if (line != null) out.print(handle(manager, line));
                    out.flush();
                } catch (IOException e) {
                    System.out.println("Connection error: " + e.getMessage());
                }
            }
        }
    }

    /** Old commands reply: id, done, title. New ones: id, done, tag, due, title. */
    static String handle(TaskManager manager, String line) {
        String[] parts = line.split(" ", 2);
        String cmd = parts[0];
        String arg = parts.length > 1 ? parts[1].trim() : "";
        String[] two = arg.split(" ", 2); // "id value"
        String value = two.length > 1 ? two[1] : "";
        boolean old = cmd.endsWith("_TASK") || cmd.equals("GET_TASKS");
        try {
            switch (cmd) {
                case "GET_TASKS": case "LIST": case "TRASH": break;
                case "ADD_TASK": manager.add(arg); break;
                case "ADD_SMART": manager.addSmart(arg); break;
                case "TOGGLE_TASK": manager.toggle(Integer.parseInt(arg)); break;
                case "DELETE_TASK": manager.delete(Integer.parseInt(arg)); break;
                case "RESTORE": manager.restore(Integer.parseInt(arg)); break;
                case "PURGE": manager.purge(Integer.parseInt(arg)); break;
                case "SET_TAG": manager.setTag(Integer.parseInt(two[0]), value); break;
                case "SET_DUE": manager.setDue(Integer.parseInt(two[0]), value); break;
                case "SNOOZE": manager.snooze(Integer.parseInt(two[0]), Integer.parseInt(value)); break;
                default: return "ERROR Unknown command\nEND\n";
            }
        } catch (Exception e) {
            return "ERROR " + e.getMessage() + "\nEND\n";
        }
        StringBuilder reply = new StringBuilder("OK\n");
        for (Task t : manager.getTasks(cmd.equals("TRASH"))) {
            reply.append(t.id).append('\t').append(t.done ? 1 : 0).append('\t');
            if (!old) reply.append(t.tag).append('\t').append(t.dueDate).append('\t');
            reply.append(t.title).append('\n');
        }
        return reply.append("END\n").toString();
    }
}
