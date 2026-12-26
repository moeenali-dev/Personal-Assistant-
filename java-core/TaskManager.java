import java.io.IOException;
import java.time.LocalDateTime;
import java.time.format.*;
import java.util.List;
import java.util.regex.*;
import java.util.stream.Collectors;

/** The only class allowed to change tasks. Every change is saved at once. */
public class TaskManager {
    private static final DateTimeFormatter FMT =
            DateTimeFormatter.ofPattern("uuuu-MM-dd HH:mm").withResolverStyle(ResolverStyle.STRICT);
    private final Storage storage;
    private final List<Task> tasks;

    TaskManager(Storage storage) throws IOException {
        this.storage = storage;
        this.tasks = storage.load();
    }

    /** trash=false gives normal tasks, trash=true gives deleted ones. */
    List<Task> getTasks(boolean trash) {
        return tasks.stream().filter(t -> t.deleted == trash).collect(Collectors.toList());
    }

    void add(String title) throws IOException { create(title, "", ""); }

    /** Understands: Submit lab #uni @2026-12-30 17:00   (or just @17:00) */
    void addSmart(String text) throws IOException {
        String due = "", tag = "";
        Matcher d = Pattern.compile("\\s@(\\d{4}-\\d\\d-\\d\\d )?(\\d\\d:\\d\\d)").matcher(text);
        if (d.find()) {
            String day = d.group(1) != null ? d.group(1) : LocalDateTime.now().format(FMT).substring(0, 11);
            due = checkDate(day + d.group(2));
            text = text.substring(0, d.start()) + text.substring(d.end());
        }
        Matcher m = Pattern.compile("(?i)\\s#(uni|projects|personal)\\b").matcher(text);
        if (m.find()) {
            tag = checkTag(m.group(1));
            text = text.substring(0, m.start()) + text.substring(m.end());
        }
        create(text, tag, due);
    }

    private void create(String title, String tag, String due) throws IOException {
        title = title.replace('\t', ' ').trim();
        if (title.isEmpty()) throw new IllegalArgumentException("Title is empty");
        int nextId = 1;
        for (Task t : tasks) nextId = Math.max(nextId, t.id + 1);
        Task t = new Task(nextId, title);
        t.tag = tag;
        t.dueDate = due;
        tasks.add(t);
        storage.save(tasks);
    }

    void toggle(int id) throws IOException {
        Task t = find(id, false);
        t.done = !t.done;
        storage.save(tasks);
    }

    void delete(int id) throws IOException { setDeleted(id, true); }

    void restore(int id) throws IOException { setDeleted(id, false); }

    private void setDeleted(int id, boolean deleted) throws IOException {
        find(id, !deleted).deleted = deleted;
        storage.save(tasks);
    }

    void purge(int id) throws IOException {
        tasks.remove(find(id, true));
        storage.save(tasks);
    }

    void setTag(int id, String tag) throws IOException {
        find(id, false).tag = checkTag(tag);
        storage.save(tasks);
    }

    void setDue(int id, String due) throws IOException {
        find(id, false).dueDate = due.isEmpty() ? "" : checkDate(due);
        storage.save(tasks);
    }

    void snooze(int id, int minutes) throws IOException {
        setDue(id, LocalDateTime.now().plusMinutes(minutes).format(FMT));
    }

    private static String checkDate(String s) {
        return LocalDateTime.parse(s, FMT).format(FMT);
    }

    private static String checkTag(String s) {
        for (String tag : new String[] {"", "Uni", "Projects", "Personal"})
            if (tag.equalsIgnoreCase(s)) return tag;
        throw new IllegalArgumentException("Unknown tag");
    }

    private Task find(int id, boolean inTrash) {
        for (Task t : tasks) if (t.id == id && t.deleted == inTrash) return t;
        throw new IllegalArgumentException("No task with id " + id);
    }
}
