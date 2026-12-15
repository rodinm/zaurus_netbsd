#include <assert.h>
#include "../apps/pda/personal.h"
#include "../apps/pda/vcard.h"

int main(void) {
    Entry a={.kind=NOTE}, rows[4];
    assert(storage(":memory:"));
    today();
    assert(!store_entry(&a));
    strcpy(a.text[NAME],"O'Brien");
    strcpy(a.text[GROUP],"Книги");
    assert(store_entry(&a));
    assert(entries(NOTE,"Книги",0,rows,4)==1);
    assert(entries(NOTE,"' OR 1",0,rows,4)==0);
    assert(toggle(&a) && entries(NOTE,"",0,rows,4)==1 && rows[0].marked);
    assert(remove_entry(&a) && !remove_entry(&a));
    assert(cents("0,09")==9 && cents("200.1")==20010);
    assert(cents("1.005")==-1 && cents("-5")==-1 && cents("1000000000")==-1);
    a=(Entry){.kind=COST};
    strcpy(a.text[NAME],"Lunch");
    strcpy(a.text[DAY],"2024-02-29");
    strcpy(a.text[AMOUNT],"1,90");
    assert(store_entry(&a));
    strcpy(day,"2024-02-29");
    assert(entries(COST,"",0,rows,4)==1 && !strcmp(rows[0].text[AMOUNT],"1.90"));
    advance(day,0,1);
    assert(!strcmp(day,"2024-03-01") && !entries(COST,"",0,rows,4));
    a=(Entry){.kind=TASK};
    strcpy(a.text[NAME],"Backup");
    strcpy(a.text[AMOUNT],"7");
    assert(!store_entry(&a));
    strcpy(a.text[DAY],"2023-02-29");
    assert(!store_entry(&a));
    strcpy(a.text[DAY],"2024-02-29");
    assert(store_entry(&a) && toggle(&a) && !strcmp(a.text[DAY],"2024-03-07"));
    strcpy(a.text[AMOUNT],"1.5");
    assert(!store_entry(&a));
    a=(Entry){.kind=CONTACT};
    strcpy(a.text[NAME],"Test, Анна");
    strcpy(a.text[DAY],"1980-03-01");
    memset(a.text[GROUP],'a',156);
    assert(store_entry(&a));
    assert(entries(EVENT,"",0,rows,4)==1 && rows[0].kind==CONTACT);
    FILE *f=tmpfile();
    assert(f && export_contacts(f) && remove_entry(&a));
    rewind(f);
    assert(import_contacts(f));
    fclose(f);
    assert(entries(CONTACT,"",0,rows,4)==1 && !strcmp(rows[0].text[NAME],a.text[NAME]));
    assert(!strcmp(rows[0].text[GROUP],a.text[GROUP]));
    f=tmpfile();
    assert(f);
    fputs("BEGIN:VCARD\nFN:Alice\nEND:VCARD\nBEGIN:VCARD\n",f);
    rewind(f);
    assert(!import_contacts(f));
    fclose(f);
    assert(entries(CONTACT,"",0,rows,4)==1);
    sqlite3_close(db);
    puts("Personal storage passed");
}
