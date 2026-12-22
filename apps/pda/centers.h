/* Additional control center pages, in the desktop process. */
#define WORKSPACE "/var/db/pda-workspace"
static int saved_view, saved_ids[6], saved_count, saved_tabs;

static void load_workspace(void) {
    saved_count=0;
    FILE *in=fopen(saved_view==2?SLEEP_SESSION:WORKSPACE,"r");
    if (!in) return;
    char folder[4098];
    int tabs, id;
    unsigned seen=0;
    if (fscanf(in,"2 %d",&tabs)==1 && tabs>=1 && tabs<=8 &&
        fgets(folder,sizeof(folder),in) && fgets(folder,sizeof(folder),in) &&
        folder[0]=='/' && strchr(folder,'\n')) {
        saved_tabs=tabs;
        while (saved_count<6 && fscanf(in,"%d",&id)==1) {
            if (id<0 || id>=APPS || id==5 || id==6 || (seen&(1U<<id))) {
                saved_count=0;
                break;
            }
            seen|=1U<<id;
            saved_ids[saved_count++]=id;
        }
    }
    fclose(in);
}

static int session_rows(int ids[6]) {
    if (!saved_view) return task_list(ids);
    memcpy(ids,saved_ids,sizeof(saved_ids));
    return saved_count;
}

static void save_workspace(void) {
    char cmd[96]="/usr/bin/pda-session workspace";
    int ids[6],n=task_list(ids),count=0;
    for (int i=0;i<n;i++) {
        if (ids[i]==6) continue; /* Do not resume Power Lab tests. */
        char num[12];
        snprintf(num,sizeof(num)," %d",ids[i]);
        strlcat(cmd,num,sizeof(cmd)); count++;
    }
    if (!count) { problem=TR("No apps to save","Нет приложений для сохранения"); return; }
    if (system(cmd)!=0) { problem=TR("Save failed","Ошибка записи"); return; }
    saved_view=1;
    load_workspace();
    line=0;
}

static void draw_sessions(void) {
    int ids[6],n=session_rows(ids);
    const char *buttons[]={TR("L  Live","L  Окна"),TR("R  Saved","R  Сеанс"),
        TR("A  Sleep","A  Сон"),TR("S  Save","S  Запись")};
    for (int i=0;i<4;i++) ui_button(i*ui_w/4,98,ui_w/4,48,buttons[i],i==saved_view);
    if (line>=n) line=n?n-1:0;
    if (!n) draw_string(32,180,saved_view?TR("No saved session","Нет сохранённого сеанса"):
                      TR("No open apps","Нет открытых окон"),UI_MUTED,1);
    for (int i=0;i<n;i++) {
        int y=150+47*i,app=ids[i];
        char s[48];
        fill_rect(20,y,ui_w-40,44,i==line?UI_FOCUS:UI_PANEL);
        if (i==line) fill_rect(20,y,4,44,UI_ACCENT);
        draw_string(34,y+14,titles[app][russian],UI_TEXT,1);
        if (children[app]) snprintf(s,sizeof(s),"PID %d",children[app]);
        else if (app==2) snprintf(s,sizeof(s),TR("Tabs %d","Вкладки %d"),saved_tabs);
        else strlcpy(s,TR("Saved","Сеанс"),sizeof(s));
        draw_string(152,y+14,s,UI_MUTED,1);
        ui_button(ui_w-222,y,saved_view?200:96,44,
            saved_view && !children[app]?TR("Restore","Восстановить"):TR("Open","Открыть"),1);
        if (!saved_view) window_control(ui_w-104,y+22,WIN_WIDTH,GLYPH_CLOSE);
    }
}

static void session_input(KeySym k,int x,int y) {
    if (y>=98 && y<146) k=x<ui_w/4?XK_l:x<ui_w/2?XK_r:x<3*ui_w/4?XK_a:XK_s;
    if (k==XK_s) { save_workspace(); return; }
    if (k==XK_l || k==XK_r || k==XK_a) { saved_view=k==XK_a?2:k==XK_r; load_workspace(); line=0; return; }
    int ids[6],n=session_rows(ids);
    if (!n) return;
    if (line>=n) line=n-1;
    if (k==XK_Up || k==XK_Down) { line=(line+n+(k==XK_Up?-1:1))%n; return; }
    if (y>=150 && y<150+n*47 && (y-150)%47<44) {
        line=(y-150)/47;
        if (!saved_view && x>=ui_w-120) k=XK_x;
        else if (x>=ui_w-222) k=XK_Return;
    }
    int app=ids[line];
    if (!saved_view && (k==XK_x || k==XK_Delete)) { closing=app; close_pid=children[app]; }
    if (k==XK_Return || k==XK_Right) {
        restoring=saved_view?saved_view+1:0;
        open_panel(0);
        launch_app(app);
        restoring=0;
    }
}

/* Keep at most 60 consecutive samples from the current power source.
 * Uptime excludes suspend. Break the plot on wall clock gaps as well. */
static void power_plot(void) {
    int pct[60],n=0,source=-1;
    long long last=0,now;
    char s[192];
    FILE *in=fopen(SESSION_DIR "/power.csv","r");
    if (in) {
        if (!fseek(in,0,SEEK_END) && ftell(in)>8192) fseek(in,-8192,SEEK_END);
        else rewind(in);
        int ac,v;
        while (fgets(s,sizeof(s),in)) {
            if (sscanf(s,"%*d,%lld,%d,%d,",&now,&ac,&v)!=3 || v<0 || v>100 || ac<0 || ac>1) {
                n=0; continue;
            }
            if (source!=ac || now<last || now-last>120) n=0;
            if (n==60) { memmove(pct,pct+1,59*sizeof(*pct)); n--; }
            pct[n++]=v; last=now; source=ac;
        }
        fclose(in);
    }
    if (source!=st.ac) n=0;
    int w=ui_w-40;
    fill_rect(20,152,w,88,UI_PANEL);
    if (!n) {
        draw_string(36,186,TR("Waiting for battery data","Ожидаем данные батареи"),UI_MUTED,1);
        return;
    }
    if (n==1) snprintf(s,sizeof(s),TR("APM   %d%%   /   First sample","APM   %d%%   /   Первый замер"),pct[0]);
    else snprintf(s,sizeof(s),TR("APM   %d%% to %d%%   /   %d samples","APM   %d%% -> %d%%   /   замеров %d"),pct[0],pct[n-1],n);
    draw_string(36,160,s,UI_TEXT,1);
    int step=(w-20)/60;
    for (int i=0;i<n;i++) {
        int h=1+pct[i]/2;
        fill_rect(ui_w-30-(n-i)*step,232-h,step-2,h,source?UI_MINT:UI_ACCENT);
    }
}

static void change_sleep_timer(void) {
    int version=str_value("hw.str.lab_version");
    int m=sleep_minutes(version);
    int next=m==0?15:m==15?30:m==30?60:m==60?120:0;
    const char *path=version==33?DAILY_LIMIT:SLEEP_LIMIT;
    const char *tmp=version==33?DAILY_LIMIT ".new":SLEEP_LIMIT ".new";
    FILE *f=fopen(tmp,"w");
    if (f) {
        int ok=fprintf(f,"%d\n",next)>0;
        if (!fclose(f) && ok && !rename(tmp,path)) return;
        unlink(tmp);
    }
    problem=TR("Save failed","Ошибка записи");
}
static void draw_power_center(void) {
    char s[160],b[32];
    if (st.batt>=0) snprintf(b,sizeof(b),"%d%%",st.batt);
    else strlcpy(b,"--",sizeof(b));
    const char *src=st.ac==0?TR("On battery","От батареи"):power_text(0);
    snprintf(s,sizeof(s),"%s   %s",b,src);
    draw_string(24,114,s,UI_TEXT,1);
    const char *names[]={"Normal","Eco","Max"};
    draw_string(ui_w-272,114,TR("Battery","Батарея"),UI_MUTED,1);
    ui_button(ui_w-206,98,50,48,"-",0);
    draw_string(ui_w-134,114,eco<0?"--":names[eco],UI_MINT,1);
    ui_button(ui_w-70,98,50,48,"+",0);
    power_plot();
    int active,dim,off,stop,idle,lid;
    FILE *in=fopen(SESSION_DIR "/policy","r");
    if (in && fscanf(in,"%*s%d%d%d%d",&active,&dim,&off,&stop)==4 && active>=0 && active<=2)
        snprintf(s,sizeof(s),TR("Now %s   Dim %ds   Dark %ds   Off %ds","Сейчас %s  Тускло %dс  Экран %dс  Выкл %dс"),names[active],dim,off,stop);
    else strlcpy(s,TR("Display policy unavailable","Нет данных об экране"),sizeof(s));
    if (in) fclose(in);
    draw_string(24,256,s,UI_TEXT,1);
    in=fopen(SESSION_DIR "/sleep","r");
    if (in && fscanf(in,"%d%d",&idle,&lid)==2)
        snprintf(s,sizeof(s),TR("STR    Idle %ds    Lid %ds    0 = off","Сон   Простой %dс    Крышка %dс    0 = выкл"),idle,lid);
    else strlcpy(s,TR("Auto sleep unavailable","Автосон недоступен"),sizeof(s));
    if (in) fclose(in);
    draw_string(24,294,s,UI_TEXT,1);
    int cycles=str_value("hw.str.cycles"),elapsed=str_value("hw.str.elapsed");
    unsigned wake=str_value("hw.str.wake");
    if (cycles>0 && elapsed>=0) snprintf(s,sizeof(s),TR("Cycles %d    Last %ds    Wake %s","Снов %d    Сон %dс    Подъём %s"),
        cycles,elapsed,wake==1?"Power":wake==0x80000000U?"RTC":"--");
    else strlcpy(s,TR("No sleep recorded","Нет данных о сне"),sizeof(s));
    draw_string(24,332,s,UI_MUTED,1);
    int version=str_value("hw.str.lab_version");
    int m=sleep_minutes(version);
    if (m) snprintf(s,sizeof(s),TR("T  Off after %dm","T  Выкл через %dм"),m);
    else strlcpy(s,TR("T  No timer","T  Без таймера"),sizeof(s));
    if (version==33) draw_string(ui_w-120,332,"W33",UI_MINT,1);
    ui_button(12,372,ui_w/2-12,56,s,1);
    ui_button(ui_w/2,372,ui_w/4,56,TR("Settings","Настройки"),0);
    ui_button(3*ui_w/4,372,ui_w/4-8,56,"B  Power Lab",0);
}
