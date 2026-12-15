local zaurus = require("zaurus")
local app = zaurus.app("Hello, Zaurus")
local count = 0
local line = app:label("Pocket Unix  /  Lua 5.4")
app:button("Count", function()
    count = count + 1
    line.text = "Clicks: " .. count
    app:message("Привет, Zaurus!")
end)
app:button("Clock", function()
    app:message(os.date("%H:%M:%S"))
end)
app:run()
