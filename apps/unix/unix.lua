local s=screen
local w,h,cw=s.w,s.h,s.control_width or 96
local function tr(a,b) return s.ru and b or a end
local function read(path,limit)
  local f=io.open(path,"rb")
  if not f then return end
  local v=f:read(limit+1) or ""
  f:close()
  if #v<=limit then return v end
end
local function exists(file)
  local f=io.open(file,"rb")
  if f then f:close(); return true end
end
if not exists("Hello.lua") then
  local demo=read("/usr/share/pocket/hello.lua",65536)
  if demo then s.save("Hello.lua",demo) end
end
local mode,tab,tabs,sel,items="main",1,{},1,{}
local message,dialog,confirm,query,ru="",nil,nil,"",false
local archive,job,hex,editorMenu
local done,visible=false,true
local actions={}
local function button(x,y,width,height,title,id,on)
  s.button(x,y,width,height,title,on)
  actions[#actions+1]={x,y,width,height,id}
end
local function buttons(labels,active)
  for i,v in ipairs(labels) do
    button((i-1)*w//#labels,h-48,w//#labels,48,v,"b"..i,i==active)
  end
end
local function status()
  if message~="" then
    s.box(0,h-74,w,26,s.focus)
    s.text(12,h-69,message,s.mint,w-24)
  end
end
local function prompt(title,callback,initial)
  dialog={title=title,fn=callback,value=initial or ""}
end
local function ask(text,fn) confirm={text=text,fn=fn} end
local function names(dir)
  local t=s.files(dir)
  table.sort(t,function(a,b) return a:lower()<b:lower() end)
  return t
end
local function sources()
  local list={}
  for _,root in ipairs({"/sd/Pocket/","/exchange/Pocket/"}) do
    for _,name in ipairs(names(root)) do list[#list+1]=root..name end
  end
  return list
end
local function listing(kind)
  mode,sel=kind,1
  if kind=="import" then items=sources()
  elseif kind=="unpack" then items=s.unpack(archive)
  else items=names(".") end
end
local function save(t)
  t=t or tabs[tab]
  if not s.save(t.name,t.data) then message=tr("Save failed","Ошибка записи");return false end
  t.dirty=false
  message=tr("Saved  ","Сохранено  ")..t.name
  return true
end
local function open(name,data)
  for i,t in ipairs(tabs) do
    if t.name==name then tab,mode=i,"edit";return end
  end
  if #tabs>=5 then message=tr("Close a tab first","Закройте вкладку");return end
  local text=data or read(name,65536)
  if not text or not utf8.len(text) or text:find("%z") then
    message=tr("Use Hex or check 64 KiB limit","Проверьте UTF-8 и размер до 64 КиБ");return
  end
  if data and exists(name) then message=tr("Already exists","Файл существует");return end
  if data and not s.save(name,data) then message=tr("Save failed","Ошибка записи");return end
  tabs[#tabs+1]={name=name,data=text:gsub("\r\n","\n"),pos=1,dirty=false}
  tab,mode=#tabs,"edit"
end
local function newfile()
  prompt(tr("Filename  /  demo.lua","Имя файла  /  demo.lua"),function(name)
    if exists(name) then message=tr("Already exists","Файл уже есть")
    elseif name:match("^[%w_][%w_.%-]*$") and #name<=48 then open(name,"");tabs[tab].dirty=true
    else message=tr("Use letters, numbers, . - _","Латиница, цифры, . - _") end
  end)
end
local function removeTab()
  table.remove(tabs,tab)
  tab=math.max(1,math.min(tab,#tabs))
  if #tabs==0 then listing("files") end
end
local function launch(name)
  local ext=name:lower():match("%.([^.]+)$")
  if ext~="lua" and ext~="sh" then message=tr("Run .lua and .sh only","Запуск только .lua и .sh");return end
  -- No file name is interpolated into a shell command.
  local command=ext=="lua" and '/usr/bin/pda_unix --run "$1"' or '/bin/sh "$1"'
  s.terminal("/bin/sh","-c",command..'; code=$?; printf "\\nExit %s   [Enter] " "$code"; read answer',"pocket","./"..name)
end
local function run()
  if save() then
    local name=tabs[tab].name
    ask(tr("Run as root? ","Запустить от root? ")..name,function() launch(name) end)
  end
end
local function prev(data,pos) return utf8.offset(data,-1,pos) or 1 end
local function nextpos(data,pos) return utf8.offset(data,2,pos) or #data+1 end
local function insert(t,start,after,txt)
  if #t.data+#txt-(after-start)>65536 then message="64 KiB";return end
  t.data=t.data:sub(1,start-1)..txt..t.data:sub(after)
  t.pos=start+#txt;t.dirty=true
end
local function findtext(replace)
  local t=tabs[tab]
  prompt(tr("Find","Найти"),function(q)
    if q=="" then return end
    query=q
    local a,b=t.data:find(q,t.pos,true)
    if not a then a,b=t.data:find(q,1,true) end
    if not a then message=tr("Not found","Не найдено");return end
    t.pos=a
    if replace then prompt(tr("Replace this match with","Заменить найденное на"),function(v)
      insert(t,a,b+1,v)
    end) end
  end,query)
end
local function lines(t)
  local out,start,row={1},1,1
  for i in t.data:gmatch("\n()") do
    out[#out+1]=i
    if i<=t.pos then start,row=i,#out end
  end
  return out,row,utf8.len(t.data,start,t.pos-1)
end
local function atcol(t,l,r,col)
  r=math.max(1,math.min(r,#l))
  local last=(l[r+1] or #t.data+2)-1
  return math.min(last,utf8.offset(t.data,math.max(0,col)+1,l[r]) or last)
end
local keywords={}
for k in ("local function end return if then else elseif while do for in repeat until break true false nil and or not done fi case esac echo exit export"):gmatch("%S+") do keywords[k]=true end
local function drawcode(str,y)
  local x=48
  while #str>0 and x<w-10 do
    local frag,color=str:match("^[%w_]+"),s.fg
    if str:sub(1,2)=="--" or str:sub(1,1)=="#" then frag,color=str,s.muted
    elseif frag and (keywords[frag] or tonumber(frag)) then color=s.orange
    elseif not frag then
      frag=str:match('^"[^"]*"') or str:match("^'[^']*'")
      if frag then color=s.mint else frag=str:match(utf8.charpattern) end
    end
    if not frag then break end
    s.text(x,y,frag,color,w-x-8)
    x=x+8*utf8.len(frag);str=str:sub(#frag+1)
  end
end
local function editor()
  local t=tabs[tab]
  for i,v in ipairs(tabs) do
    local size=w//#tabs
    button((i-1)*size,47,size,40,(v.dirty and "*" or "")..v.name:sub(1,size//8-3),"t"..i,i==tab)
  end
  local l,row,col=lines(t)
  local space=(h-166)//18
  local first=math.max(1,row-space+1)
  local shift=math.max(0,col-(w-74)//8)
  t.first,t.shift=first,shift
  for r=first,math.min(#l,first+space-1) do
    local y=90+(r-first)*18
    if r==row then s.box(0,y,w,18,s.focus) end
    s.text(4,y,tostring(r),s.muted,42)
    local start=atcol(t,l,r,shift)
    local line=t.data:sub(start,(l[r+1] or #t.data+2)-2)
    drawcode(line:gsub("\t"," "),y)
    if r==row then s.box(48+(col-shift)*8,y,2,16,s.mint) end
  end
  s.text(10,h-68,(ru and "RU   " or "EN   ")..row..":"..(col+1).."    Ctrl+S  Save    Ctrl+R  Run",s.muted)
  if editorMenu then buttons({"Find","Replace","EN/RU","New","Close","<"})
  else buttons({tr("Save","Запись"),tr("Run","Пуск"),"Tab",tr("More","Ещё"),tr("Files","Файлы"),"Unix"},2) end
end
local function typing(key,ch)
  if type(ch)~="string" or #ch~=1 or ch:byte()<32 or ch:byte()>126 then return "" end
  if ru then
    local i=("qwertyuiop[]asdfghjkl;'zxcvbnm,."):find(ch:lower(),1,true)
    if i then
      local abc=ch:match("%u") and "ЙЦУКЕНГШЩЗХЪФЫВАПРОЛДЖЭЯЧСМИТЬБЮ" or "йцукенгшщзхъфывапролджэячсмитьбю"
      return abc:sub(2*i-1,2*i)
    end
  end
  return ch
end
local function editkey(key,ch,ctrl)
  local t=tabs[tab]
  local i=key:match("^t(%d)$")
  if i then tab=tonumber(i);return end
  if editorMenu and key:match("^b%d$") then
    editorMenu=false
    if key=="b1" then findtext(false)
    elseif key=="b2" then findtext(true)
    elseif key=="b3" then ru=not ru
    elseif key=="b4" then newfile()
    elseif key=="b5" then
      if t.dirty then ask(tr("Discard unsaved tab?","Закрыть без сохранения?"),removeTab)
      else removeTab() end
    end
    return
  end
  if key=="Escape" or key=="b6" then mode="main";editorMenu=false
  elseif key=="b1" or ctrl and key=="s" then save()
  elseif key=="b2" or ctrl and key=="r" then run()
  elseif key=="Tab" or key=="b3" then tab=tab%#tabs+1
  elseif key=="b4" then editorMenu=true
  elseif key=="b5" then listing("files")
  elseif ctrl and key=="f" then findtext(false)
  elseif ctrl and key=="h" then findtext(true)
  elseif ctrl and key=="n" then newfile()
  elseif key=="Left" then t.pos=prev(t.data,t.pos)
  elseif key=="Right" then t.pos=nextpos(t.data,t.pos)
  elseif key=="Up" or key=="Down" or key=="Home" or key=="End" then
    local l,r,c=lines(t)
    if key=="Home" then t.pos=l[r]
    elseif key=="End" then t.pos=(l[r+1] or #t.data+2)-1
    elseif key=="Up" and r>1 or key=="Down" and r<#l then
      t.pos=atcol(t,l,r+(key=="Up" and -1 or 1),c)
    end
  elseif key=="BackSpace" and t.pos>1 then insert(t,prev(t.data,t.pos),t.pos,"")
  elseif key=="Delete" then insert(t,t.pos,nextpos(t.data,t.pos),"")
  elseif key=="Return" then insert(t,t.pos,t.pos,"\n")
  elseif not ctrl then
    local v=typing(key,ch)
    if #v>0 then insert(t,t.pos,t.pos,v) end
  end
end

local titles={main="Pocket Unix",edit="Pocket Edit",files=tr("Projects","Проекты"),import=tr("Import","Импорт"),
  archive=tr("Archives","Архивы"),unpack=tr("Extract","Извлечь"),hex="Hex",bytes="Hex",monitor=tr("Monitor","Монитор"),
  guide=tr("Guide","Справка"),jobs=tr("Timer","Таймер")}
local menu={{"Edit","Редактор"},{"System","Система"},{"Lua","Lua"},{"Import","Импорт"},{"Archives","Архивы"},
            {"Hex","Hex"},{"Timer","Таймер"},{"Serial","Порт"},{"Guide","Справка"}}
local hints={"Lua / sh / txt","CPU + RAM","Lua 5.4","CF / SD","ZIP / TAR","00 - FF","Run later","cu / tty","Unix + SDK"}
local function main()
  local width,height=(w-20)//3,(h-104)//3
  for i,a in ipairs(menu) do
    local x,y=10+(i-1)%3*width,56+(i-1)//3*height
    s.box(x+4,y+4,width-8,height-8,s.panel)
    s.box(x+12,y+12,22,22,s.mint)
    s.text(x+19,y+15,tostring(i),s.bg)
    local label=tr(a[1],a[2])
    s.text(x+width//2-utf8.len(label)*4,y+height//2-8,label,s.fg)
    s.text(x+width//2-#hints[i]*4,y+height-34,hints[i],s.muted)
    actions[#actions+1]={x,y,width,height,tostring(i)}
  end
  s.text(16,h-32,job and ("Timer  "..job.name) or "/root/Pocket    Ctrl+Tab",s.mint)
end
local function mainkey(k)
  if k=="1" then if #tabs>0 then mode="edit" else listing("files") end
  elseif k=="2" then mode="monitor";sel=1
  elseif k=="3" then s.terminal("/usr/bin/lua","-i")
  elseif k=="4" then listing("import")
  elseif k=="5" then listing("archive")
  elseif k=="6" then listing("hex")
  elseif k=="7" then listing("jobs")
  elseif k=="8" then
    prompt("Serial device  /dev/ttyXX",function(dev)
      if dev:match("^/dev/tty[%w]+$") then
        prompt("Baud",function(rate)
          if rate:match("^%d+$") then s.terminal("/usr/bin/cu","-l",dev,"-s",rate) end
        end,"9600")
      end
    end,"/dev/tty00")
  elseif k=="9" then mode="guide";sel=1 end
end
local function listrows() return (h-164)//40 end
local function drawlist()
  local rows=listrows()
  local first=(sel-1)//rows*rows+1
  s.text(16,58,mode=="import" and "/sd/Pocket   /exchange/Pocket" or
    mode=="unpack" and archive or "/root/Pocket",s.muted,w-110)
  s.text(w-92,58,(#items>0 and sel or 0).." / "..#items,s.mint)
  if #items==0 then s.text(16,100,tr("No files here","Нет файлов"),s.muted) end
  for i=first,math.min(#items,first+rows-1) do
    local y=82+(i-first)*40
    s.box(10,y,w-20,37,i==sel and s.focus or s.panel)
    s.text(20,y+10,items[i],i==sel and s.mint or s.fg,w-40)
    actions[#actions+1]={10,y,w-20,37,"row"..i}
  end
  if mode=="archive" then buttons({"<",">","ZIP","TAR","TGZ",tr("Open","Открыть")})
  elseif mode=="files" then buttons({"<",">",tr("Open","Открыть"),tr("New","Новый"),"Tabs"},3)
  elseif mode=="jobs" then buttons({"<",">",tr("Delay","Через"),tr("Cancel","Отмена")})
  else buttons({"<",">",mode=="import" and tr("Copy","Копия") or mode=="unpack" and tr("Extract","Извлечь") or tr("Open","Открыть")},3) end
end
local function listkey(k)
  local row=k:match("^row(%d+)$")
  if row then sel=tonumber(row);return end
  if mode=="files" and (k=="n" or k=="b4") then newfile();return end
  if mode=="files" and k=="b5" and #tabs>0 then mode="edit";return end
  if mode=="jobs" and k=="b4" then job=nil;message="Timer off";return end
  if #items==0 then return end
  local file=items[sel]
  if k=="Down" or k=="Up" or k=="b1" or k=="b2" then
    local jump=({Down=1,Up=-1,b1=-listrows(),b2=listrows()})[k]
    sel=math.max(1,math.min(#items,sel+jump))
  elseif mode=="archive" and (k=="b3" or k=="b4" or k=="b5") then
    local dest=file..({b3=".zip",b4=".tar",b5=".tgz"})[k]
    local ok=s.pack(file,dest,k=="b3",k=="b5")
    message=ok and dest or tr("Failed or file exists","Ошибка или файл уже есть")
    listing("archive")
  elseif k=="Return" or k=="b3" or k=="b6" then
    if mode=="files" then open(file)
    elseif mode=="archive" then archive=file;listing("unpack")
    elseif mode=="unpack" then
      local ok=s.unpack(archive,sel)[1]
      message=ok or tr("Cannot extract or file exists","Ошибка или файл уже есть")
    elseif mode=="import" then
      local dest=file:match("[^/]+$")
      if exists(dest) then message=tr("Already exists","Файл уже есть");return end
      local data=read(file,4*1024*1024)
      message=data and s.save(dest,data) and dest or tr("Read or write error","Ошибка или больше 4 МиБ")
    elseif mode=="hex" then
      local data=read(file,65536)
      if not data or #data==0 then message="1 - 65536 bytes";return end
      hex={name=file,data=data,pos=1};mode="bytes"
    elseif mode=="jobs" then
      if not file:lower():match("%.lua$") and not file:lower():match("%.sh$") then message="Lua / sh";return end
      prompt(tr("Delay in seconds (1-86400)","Задержка в секундах"),function(v)
        local n=math.tointeger(v)
        if n and n>=1 and n<=86400 then
          ask(tr("Run later as root? ","Запуск от root? ")..file,function()
            job={name=file,at=os.time()+n};mode="main"
          end)
        end
      end,"60")
    end
  end
end

local procs={}
local function sample()
  local f=io.popen("/bin/ps ax -o pid,pcpu,rss,comm")
  if not f then return end
  local old=procs[sel]
  procs={}
  for line in f:lines() do
    local pid,cpu,rss,name=line:match("^%s*(%d+)%s+([%d.]+)%s+(%d+)%s+(.+)$")
    if pid then procs[#procs+1]={pid=tonumber(pid),cpu=tonumber(cpu),rss=tonumber(rss),name=name} end
  end
  f:close()
  table.sort(procs,function(a,b) return a.rss>b.rss end)
  sel=1
  for i,p in ipairs(procs) do if old and p.pid==old.pid then sel=i end end
end
local function monitor()
  local first=(sel-1)//listrows()*listrows()+1
  s.text(w//2-192,58,"   PID   CPU %    RAM KiB   Process",s.muted)
  for i=first,math.min(#procs,first+listrows()-1) do
    local p=procs[i]
    local y=82+(i-first)*40
    button(10,y,w-20,38,("%6d   %5.1f   %7d   %-24.24s"):format(p.pid,p.cpu,p.rss,p.name),"row"..i,i==sel)
  end
  buttons({"<",">",tr("End process","Завершить")})
end
local function bytes()
  local rows=(h-148)//22
  local first=(hex.pos-1)//(8*rows)*8*rows+1
  s.text(16,58,hex.name.."    "..(hex.pos-1).." / "..#hex.data,s.mint,w-32)
  for r=0,rows-1 do
    local i=first+r*8
    if i>#hex.data then break end
    local line=hex.data:sub(i,i+7)
    local y=86+r*22
    s.text(16,y,("%04X"):format(i-1),s.muted)
    for j=1,#line do
      local x=72+32*(j-1)
      if i+j-1==hex.pos then s.box(x-4,y-2,24,20,s.focus) end
      s.text(x,y,("%02X"):format(line:byte(j)),s.fg)
      actions[#actions+1]={x-4,y-2,32,22,"byte"..(i+j-1)}
    end
    s.text(340,y,(line:gsub("[^ -~]",".")),s.mint)
  end
  buttons({"<",">","00-FF",tr("Save copy","Копия")})
end
local function bytekey(k)
  local jump=({Left=-1,Right=1,Up=-8,Down=8,b1=-8*((h-148)//22),b2=8*((h-148)//22)})[k]
  hex.pos=tonumber(k:match("^byte(%d+)$")) or math.max(1,math.min(#hex.data,hex.pos+(jump or 0)))
  if k=="b3" or k=="Return" then
    prompt("HEX  00 - FF",function(v)
      if v:match("^%x%x$") then
        hex.data=hex.data:sub(1,hex.pos-1)..string.char(tonumber(v,16))..hex.data:sub(hex.pos+1)
        hex.dirty=true
      end
    end)
  elseif k=="b4" then
    local dest=hex.name..".bin"
    if not exists(dest) and s.save(dest,hex.data) then message=dest;hex.dirty=false
    else message=tr("Cannot create copy","Ошибка создания копии") end
  end
end
local help={
  "1   Edit    Hello.lua > Run > Y",
  "Ctrl+S   Save    Ctrl+R   Run    Ctrl+N   New",
  "Ctrl+F   Find    Ctrl+H   Replace    More > EN/RU",
  tr("4   Import from CF or SD /Pocket","4   Импорт с CF или SD из /Pocket"),
  tr("Only run trusted files (root)","Запускайте только доверенный код (root)"),
  "5   ZIP / TAR / TGZ     6   Hex > .bin",
  "7   Timer    8   Serial    3   Lua > os.exit()",
  'local z = require("zaurus")',
  'local app = z.app("Demo")',
  'app:label("Hello!")',
  'app:run()',
  "sh     pwd    ls -la    df -h    ps ax    man ls"
}
local function closeEditor()
  local dirty=mode=="bytes" and hex.dirty
  for _,t in ipairs(tabs) do dirty=dirty or t.dirty end
  if not dirty then done=true;return end
  confirm={saving=true,text=tr("Save all changes?","Сохранить все изменения?")}
end
local function back()
  if mode=="main" then closeEditor()
  elseif mode=="bytes" and hex.dirty then
    ask(tr("Discard edits?","Выйти без записи?"),function() listing("hex") end)
  elseif mode=="bytes" then listing("hex")
  elseif mode=="unpack" then listing("archive")
  else mode="main";editorMenu=false end
end
local function handle(k,ch,ctrl)
  if confirm and confirm.saving then
    if k=="n" or k=="cancel" or k=="Escape" then confirm=nil
    elseif k=="d" or k=="discard" then done=true
    elseif k=="s" or k=="save" then
      confirm=nil
      if mode=="bytes" and hex.dirty then
        bytekey("b4")
        if hex.dirty then return end
      end
      for i,t in ipairs(tabs) do
        if t.dirty and not save(t) then tab,mode=i,"edit";return end
      end
      done=true
    end
  elseif confirm then
    local c=confirm
    if k=="y" or k=="yes" then confirm=nil;c.fn()
    elseif k=="n" or k=="cancel" or k=="Escape" then confirm=nil end
  elseif dialog then
    local d=dialog
    if k=="Return" or k=="ok" then dialog=nil;d.fn(d.value)
    elseif k=="Escape" or k=="cancel" then dialog=nil
    elseif k=="BackSpace" then d.value=d.value:sub(1,prev(d.value,#d.value+1)-1)
    elseif #d.value<192 then d.value=d.value..typing(k,ch) end
  elseif k=="close" then closeEditor()
  elseif k=="home" then s.home()
  elseif k=="back" or k=="Escape" or (mode~="edit" and k=="q") then back()
  elseif mode=="main" then mainkey(k); if mode=="monitor" then procs={};sample() end
  elseif mode=="edit" then editkey(k,ch,ctrl)
  elseif mode=="bytes" then bytekey(k)
  elseif mode=="monitor" then
    local jump=({Up=-1,Down=1,b1=-listrows(),b2=listrows()})[k]
    sel=tonumber(k:match("^row(%d+)$")) or math.max(1,math.min(#procs,sel+(jump or 0)))
    local p=procs[sel]
    if k=="b3" and p and p.pid>1 and not p.name:match("pda_home") and not p.name:match("Xorg") and not p.name:match("/X$") and not p.name:match("pda_idle") then
      ask("SIGTERM  "..p.pid.."  "..p.name,function()
        sample()
        local now=procs[sel]
        message=now and now.name==p.name and now.pid==p.pid and s.finish(p.pid) and "SIGTERM" or "Failed"
      end)
    end
  elseif mode~="guide" then listkey(k) end
end
while not done do
  actions={}
  s.header(titles[mode])
  if mode~="main" then button(w-2*cw-72,0,72,46,tr("Back","Назад"),"back") end
  s.controls()
  if s.desktop then actions[#actions+1]={w-2*cw,0,cw,46,"home"} end
  actions[#actions+1]={w-cw,0,cw,46,"close"}
  if mode=="main" then main()
  elseif mode=="edit" then editor()
  elseif mode=="bytes" then bytes()
  elseif mode=="monitor" then monitor()
  elseif mode=="guide" then
    for i,v in ipairs(help) do s.text(16,36+i*30,v,i>=8 and s.mint or s.fg,w-32) end
  else drawlist() end
  status()
  if confirm or dialog then
    actions={}
    s.box(12,132,w-24,196,s.bg)
    s.box(12,132,w-24,196,s.mint,true)
    s.text(26,154,confirm and confirm.text or dialog.title,s.fg,w-52)
    if dialog then s.text(26,196,dialog.value.."_",s.mint,w-52) end
    if confirm and confirm.saving then
      local x=w//2-222
      button(x+8,248,140,54,tr("S  Save","S  Сохранить"),"save",true)
      button(x+152,248,140,54,tr("D  Discard","D  Не сохранять"),"discard")
      button(x+296,248,140,54,tr("N  Cancel","N  Отмена"),"cancel")
    else
      button(24,248,w//2-32,60,tr("Cancel","Отмена"),"cancel")
      button(w//2+8,248,w//2-32,60,confirm and tr("Yes","Да") or "OK",confirm and "yes" or "ok",true)
    end
  end
  local ev,k,ch,ctrl=s.event(visible and (job or mode=="monitor") and 2000 or -1)
  if ev=="visible" or ev=="hidden" then visible=ev=="visible" end
  if ev=="tap" then
    local x,y=k,ch
    k,ch="",""
    for _,a in ipairs(actions) do
      if x>=a[1] and y>=a[2] and x<a[1]+a[3] and y<a[2]+a[4] then k=a[5];break end
    end
    if k=="" and mode=="edit" and not (dialog or confirm) and y>=90 and y<h-74 then
      local t=tabs[tab]
      t.pos=atcol(t,lines(t),t.first+(y-90)//18,t.shift+(x-48)//8)
    end
  end
  if ev=="tap" or ev=="key" then message="";handle(k,ch,ctrl)
  elseif ev=="timer" and mode=="monitor" and not confirm then sample() end
  if visible and job and job.at<=os.time() and not (dialog or confirm) and not done then
    local name=job.name;job=nil;launch(name)
  end
end
