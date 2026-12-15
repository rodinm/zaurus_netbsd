static const char note_schema[]=
        "CREATE TABLE IF NOT EXISTS items("
        "id INTEGER PRIMARY KEY, kind INTEGER NOT NULL, marked INTEGER NOT NULL,"
        "name TEXT NOT NULL, info TEXT NOT NULL, category TEXT NOT NULL,"
        "day TEXT NOT NULL, cents INTEGER NOT NULL);"
        "CREATE INDEX IF NOT EXISTS agenda ON items(kind,day);";
