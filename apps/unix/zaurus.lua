-- The public Lua SDK. Scripts run under pda_unix --run, with full local permissions.
local z = {}
local s = assert(screen, "Use pda_unix --run /root/Pocket/your.lua")
function z.app(title)
  local app = {title=title, items={}, status="", running=true}
  function app:label(text)
    local item={text=text}
    table.insert(self.items,item)
    return item
  end
  function app:button(text,fn)
    local item=self:label(text)
    item.fn=fn
    return item
  end
  function app:message(text) self.status=tostring(text) end
  function app:quit() self.running=false end
  function app:run()
    local at,limit=1,(s.h-100)//48
    while self.running do
      s.header(self.title)
      local cw=s.control_width or 96
      s.controls()
      for i=at,math.min(#self.items,at+limit-1) do
        local a,y=self.items[i],50+(i-at)*48
        if a.fn then s.button(10,y,s.w-20,48,(i-at+1).."  "..a.text,true)
        else s.text(20,y+15,a.text,s.fg,s.w-40) end
      end
      s.text(14,s.h-33,self.status,s.mint,s.w-174)
      if #self.items>limit then
        s.button(s.w-148,s.h-48,74,48,"<")
        s.button(s.w-74,s.h-48,74,48,">")
      end
      local event,x,y=s.event()
      local choice
      if event=="tap" then
        if y<46 and x>=s.w-cw then self:quit()
        elseif y<46 and x>=s.w-2*cw and s.desktop then s.home()
        elseif y>=s.h-48 and x>=s.w-148 then x=x<s.w-74 and "Left" or "Right"
        elseif y>=50 and y<50+limit*48 then choice=at+(y-50)//48 end
      elseif event=="key" then
        if x=="q" or x=="Escape" then self:quit() end
        if tonumber(x) then choice=at+tonumber(x)-1 end
      end
      if x=="Left" then at=math.max(1,at-limit) end
      if x=="Right" and at+limit<=#self.items then at=at+limit end
      if choice and self.items[choice] and self.items[choice].fn then self.items[choice].fn() end
    end
  end
  return app
end
return z
