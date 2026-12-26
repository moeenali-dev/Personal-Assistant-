/** One to-do item. Think of it as a single sticky note. */
public class Task {
    int id;
    String title = "";
    boolean done = false;
    String tag = "";      // used in Phase 2
    String dueDate = "";  // used in Phase 3
    String notes = "";
    boolean deleted = false; // true = in Trash

    Task() { }

    Task(int id, String title) {
        this.id = id;
        this.title = title;
    }
}
