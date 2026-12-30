#include "sql_vfs.h"

int main(void) {
    sqlite3 *db = NULL;
    if (sqlite3_open(":memory:", &db) != SQLITE_OK)
        return 1;
    char *error = NULL;
    const char *sql = "pragma temp_store=memory;"
                      "create table t(id integer primary key, grp int, name text);"
                      "with recursive n(i) as (values(1) union all select i+1 from n where i<1000)"
                      " insert into t select i, i%5, printf('row-%04d',i) from n;"
                      "create index by_grp on t(grp);"
                      "begin; delete from t where grp=1; rollback;"
                      "select count(*),sum(id),avg(id),min(name),max(name) from t;"
                      "select a.grp, count(*), sum(b.id) from t a join t b on b.id=a.id+1"
                      " group by a.grp order by 1;"
#ifdef IRON_UTC
                      "select datetime(951782400,'unixepoch','localtime'),"
                      " datetime(2147483648,'unixepoch','localtime');"
#endif
                      "select json_extract('{\"name\":\"IronC\"}', '$.name'), sqlite_version();"
                      "pragma integrity_check;";
    if (sqlite3_exec(db, sql, row, NULL, &error) != SQLITE_OK) {
        fprintf(stderr, "%s\n", error);
        sqlite3_free(error);
        sqlite3_close(db);
        return 2;
    }
    return sqlite3_close(db);
}
