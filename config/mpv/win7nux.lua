-- Win7Nux • Now Playing controls for mpv
local mp = require "mp"
local assdraw = require "mp.assdraw"
local get, number, native = mp.get_property, mp.get_property_number, mp.get_property_native
if not native("osc") or get("vid") == "no" or get("vo") == "null" then return end
mp.set_property_bool("osc", false)
mp.set_property_bool("osd-bar", false)
if get("force-window") == "no" then mp.set_property("force-window", "yes") end

-- WMP 12 resources imported from the user's Windows installation.
local utils = require "mp.utils"
local asset_dir = mp.command_native({"expand-path","~~home/win7nux/"})
local atlas = asset_dir.."controls.bgra"
local sprites
local manifest = io.open(asset_dir.."controls.json","r")
if manifest then
    sprites = utils.parse_json(manifest:read("*a"))
    manifest:close()
    if type(sprites) ~= "table" or not sprites.track or not utils.file_info(atlas)
        or not utils.file_info(asset_dir.."background.jpg") then sprites = nil end
end
local motion = sprites and sprites.steps and sprites.regions ~= nil
local opacity = motion and 0 or 1
local glow = 0
local slots = {}
local function clear(id)
    if slots[id] then mp.commandv("overlay-remove",id); slots[id] = nil end
end
local function clear_all()
    for id in pairs(slots) do clear(id) end
end
local function bitmap(id,key,x,y,dw,dh,sx,sy,sw,sh)
    local entry = sprites[tostring(key)]
    local stride = entry[2]*4
    local offset = entry[1]+(sx or 0)*4+(sy or 0)*stride
    if motion and id~=2 then
        local alpha = opacity * (id==3 and glow or 1)
        local frame = math.floor((1-alpha)*sprites.steps+0.5)
        if frame>=sprites.steps then clear(id); return end
        offset = offset + frame*sprites.stride
    end
    sw,sh = sw or entry[2], sh or entry[3]
    x,y = math.floor(x+0.5),math.floor(y+0.5)
    dw,dh = math.floor((dw or sw)+0.5),math.floor((dh or sh)+0.5)
    if dw<1 or dh<1 then clear(id); return end
    local state = table.concat({offset,x,y,dw,dh,sw,sh},":")
    if slots[id] ~= state then
        mp.commandv("overlay-add",id,x,y,atlas,offset,"bgra",sw,sh,stride,dw,dh)
        slots[id] = state
    end
end
local album, canvas, resize
local function backdrop(w,h)
    local size = math.max(1,math.min(236,math.floor(math.min(w,h)*0.64)))
    if not album then
        bitmap(2,"art",(w-size)/2,(h-size)/2,size,size)
        return
    end
    -- Scale the backdrop separately from the square album artwork. Settle
    -- window resizes before rebuilding the still-image filter.
    local dims = w.."x"..h
    if dims == canvas then return end
    canvas = dims
    if resize then resize:kill() end
    resize = mp.add_timeout(0.15,function()
        local bg = asset_dir.."background.jpg"
        if bg:find("[^%w_/%-%. ]") then return end
        local graph = string.format("movie='%s',scale=%d:%d,setsar=1[bg];[in]scale=%d:%d[art];[bg][art]overlay=(W-w)/2:(H-h)/2:shortest=1:format=rgb",bg,w,h,size,size)
        local filters = native("vf",{})
        for i=#filters,1,-1 do
            if filters[i].label=="win7nux-art" then table.remove(filters,i) end
        end
        filters[#filters+1]={name="lavfi",label="win7nux-art",params={graph=graph}}
        mp.set_property_native("file-local-options/vf",filters)
    end)
end

local tr = (os.getenv("LC_ALL") or os.getenv("LC_MESSAGES") or os.getenv("LANG") or ""):match("^tr")
local function label(en, tur) return tr and tur or en end
local function clock(t)
    t = math.floor(math.max(t, 0))
    return (t >= 3600 and string.format("%d:", math.floor(t / 3600)) or "")
        .. string.format("%02d:%02d", math.floor(t / 60) % 60, t % 60)
end
local function clamp(v) return math.min(1, math.max(0, v)) end
local overlay = mp.create_osd_overlay("ass-events")
overlay.z = 1000
local visible_until, scale, buttons, drag = 0, 1, {}, nil
local audio, shuffled, selecting = false, false, false
local timer, pressed, pointer, minimized
local lastFrame, restoreAt = mp.get_time(), nil
local tipKey, tipSince
local scanStart, scanTime, scanning
local function wake()
    if not timer or minimized then return end
    if not timer:is_enabled() then lastFrame=mp.get_time() end
    if timer.timeout > 1/60 then
        timer:stop()
        timer.timeout = 1/60
    end
    if not timer:is_enabled() then timer:resume() end
end
local idleDelay = 0.8
local function reveal()
    visible_until = mp.get_time() + idleDelay
    wake()
end
local function play() mp.commandv("cycle", "pause") end
local function stop()
    mp.set_property_bool("pause", true)
    if native("seekable") then mp.commandv("seek", 0, "absolute+exact") end
end
local focused
local function previous()
    focused = "prev"
    if number("playlist-pos", 0) > 0 then mp.commandv("playlist-prev", "weak")
    elseif native("seekable") then mp.commandv("seek", 0, "absolute+exact") end
end
local function next_track()
    focused = "next"
    mp.commandv("playlist-next", "weak")
end
local function mute() mp.commandv("cycle", "mute") end
local function fullscreen() mp.commandv("cycle", "fullscreen") end
local function repeat_list() mp.commandv("cycle-values", "loop-playlist", "inf", "no") end
local function shuffle()
    if number("playlist-count", 0) < 2 then return end
    shuffled = not shuffled
    mp.commandv(shuffled and "playlist-shuffle" or "playlist-unshuffle")
end
local function playlist() mp.commandv("script-binding", "select/select-playlist") end
local function open_file()
    if selecting then return end
    selecting = true
    mp.command_native_async({name="subprocess", args={"zenity", "--file-selection", "--title=" .. label("Open media", "Medya aç")},
        capture_stdout=true, playback_only=false}, function(ok, result)
        selecting = false
        if not ok or result.status < 0 then
            mp.osd_message(label("Install Zenity or drop a file here", "Zenity kur veya dosyayı buraya sürükle"))
        elseif result.status == 0 then
            local path = result.stdout:gsub("\n$", "")
            if path ~= "" then mp.commandv("loadfile", path, "replace") end
        end
    end)
end

local function bind(key, name, action, repeats)
    mp.add_key_binding(key, name, function() focused = nil; reveal(); action() end, {repeatable=repeats or false})
end
bind("Ctrl+p", "play", play)
bind("Ctrl+s", "stop", stop)
bind("Ctrl+b", "previous", previous)
bind("Ctrl+f", "next", next_track)
bind("Ctrl+t", "repeat", repeat_list)
bind("Ctrl+h", "shuffle", shuffle)
bind("Ctrl+l", "playlist", playlist)
bind("Ctrl+o", "open", open_file)
bind("Alt+ENTER", "fullscreen", fullscreen)
bind("F7", "mute", mute)
bind("F8", "quieter", function() mp.commandv("add", "volume", -5) end, true)
bind("F9", "louder", function() mp.commandv("add", "volume", 5) end, true)
bind("Ctrl+Shift+c", "captions", function() mp.commandv("cycle", "sub-visibility") end)
bind("Ctrl+Shift+f", "faster", function() mp.set_property_number("speed", 1.4) end)
bind("Ctrl+Shift+g", "normal", function() mp.set_property_number("speed", 1) end)
bind("Ctrl+Shift+s", "slower", function() mp.set_property_number("speed", 0.5) end)

local function mouse()
    local x, y = mp.get_mouse_pos()
    return x / scale, y / scale
end
local regions = {[play]="p",[previous]="b",[next_track]="f",[stop]="s"}
local function region(x,y,c,base)
    local col,row = math.floor((x-c+101)*2), math.floor((y-base+25)*2)
    if col<0 or row<0 or col>=338 or row>=102 then return end
    local i=row*338+col+1
    return sprites.regions:sub(i,i)
end
local function hit()
    local x, y = mouse()
    for _, b in ipairs(buttons) do
        if b.region then
            if region(x,y,b.center,b.y)==b.region then return b end
        elseif x >= b.x and x <= b.x+b.w and math.abs(y-b.y) <= b.h then return b end
    end
end
local function adjust(b, exact)
    local v = clamp((mouse()-b.x)/b.w)
    if b.slider == "volume" then
        mp.set_property_bool("mute", false)
        mp.set_property_number("volume", math.floor(v*100+0.5))
    elseif native("seekable") then
        mp.commandv("seek", v*100, exact and "absolute-percent+exact" or "absolute-percent+keyframes")
    end
end
local function press()
    focused = nil
    reveal()
    local b = hit()
    if not b then return end
    if b.slider then
        drag = b
    else
        pressed = b.action
        if motion and (pressed==previous or pressed==next_track) and native("seekable") then
            scanStart = mp.get_time()+1
        end
    end
end
local function release()
    local b = hit()
    if drag then adjust(drag, true) end
    local action = not scanning and pressed
    drag, pressed, scanStart, scanning = nil, nil, nil, nil
    if action and (not motion or pointer) and b and b.action==action then action() end
    reveal()
end
local section = "win7nux-bar"
mp.set_key_bindings({{"MBTN_LEFT", release, press}, {"MBTN_LEFT_DBL", function() end}}, section, "force")
local corner = "win7nux-playlist"
mp.set_key_bindings({{"MBTN_LEFT",release,press}},corner,"force")
local enabled = false
local function bar_area(w,h,top)
    if top then
        mp.set_mouse_area(0, math.floor(top*scale), w, h, section)
        if sprites then mp.set_mouse_area(math.floor(w-36*scale),0,w,math.ceil(36*scale),corner) end
        if not enabled then
            mp.enable_key_bindings(section)
            if sprites then mp.enable_key_bindings(corner) end
            enabled = true
        end
    elseif enabled then
        mp.disable_key_bindings(section)
        mp.disable_key_bindings(corner)
        enabled = false
    end
end
mp.register_event("end-file",function()
    if resize then resize:kill() end
    album,canvas,pressed,drag = nil,nil,nil,nil
    tipKey,scanStart,scanning = nil,nil,nil
    buttons = {}
    glow = 0
    clear_all()
    timer:stop()
    overlay:remove()
    bar_area()
end)
mp.observe_property("mouse-pos", "native", function(_, pos)
    pointer = pos and pos.hover
    if pointer then reveal() elseif enabled then wake() end
end)
mp.observe_property("window-minimized","bool",function(_, value)
    if not motion then return end
    if value then
        minimized = true
        pressed,drag,scanStart,scanning = nil,nil,nil,nil
        opacity = 0
        timer:stop()
        overlay:remove()
        clear_all()
        bar_area()
    elseif minimized then
        minimized = false
        restoreAt = mp.get_time()+0.25
        reveal()
    end
end)
mp.observe_property("osd-dimensions","native",function()
    if not minimized then reveal() end
end)
mp.register_event("file-loaded", function()
    clear_all()
    audio = not native("current-tracks/video") or native("current-tracks/video/albumart", false)
    if audio and sprites then
        mp.set_property_bool("file-local-options/keepaspect",false)
        if get("geometry","")=="" and get("autofit","")=="" and get("autofit-smaller","")=="" then
            mp.set_property("file-local-options/autofit-smaller","640x360")
        end
        album = native("current-tracks/video") ~= nil
        if not album then
            mp.commandv("video-add",asset_dir.."background.jpg","select","Win7Nux","","yes")
        end
    end
    drag = nil
    reveal()
end)
mp.observe_property("pause", "bool", reveal)
mp.observe_property("volume", "number", reveal)

-- Keep the edge shading in the text layer so it cannot obscure the clock.
local shade = {}
local function vignette(w,h)
    local level = math.floor(opacity*36+0.5)
    if shade.w==w and shade.h==h and shade.level==level then return shade.data end
    local rows = {}
    local depth = math.floor(math.min(h/2,152))
    for y=0,depth-1 do
        local i = math.floor(152*y/depth)
        for side=0,1 do
            local row = side==0 and y or h-y-1
            local alpha = sprites.smoke[side==0 and i+1 or 305-i]
            rows[#rows+1] = string.format(
                "{\\an7\\pos(0,%d)\\bord0\\shad0\\1c&H000000&\\1a&H%02X&\\p1}m 0 0 l %d 0 %d 1 0 1",
                row,255-math.floor(alpha*0.55*level/36+0.5),w,w)
        end
    end
    shade = {w=w,h=h,level=level,data=table.concat(rows,"\n")}
    return shade.data
end

local function draw()
    local pw, ph = mp.get_osd_size()
    if minimized or native("idle-active") then timer:stop(); return end
    if pw < 1 or ph < 1 then return end
    local now=mp.get_time()
    local dt=math.max(0,now-lastFrame)
    lastFrame=now
    local paused = native("pause")
    if pressed or drag then visible_until=now+idleDelay end
    if motion then
        if restoreAt and now<restoreAt then return end
        if scanStart and now>=scanStart and (not scanning or now-scanTime>=0.1) then
            local target = hit()
            if target and target.action==pressed then
                local delta = pressed==previous and -1 or 1
                local position = number("time-pos",0)
                mp.commandv("seek",math.max(0,math.min(number("duration",math.huge)-0.1,position+delta)),"absolute+exact")
                scanning,scanTime = true,now
            end
        end
        if now > visible_until then
            opacity = math.max(0, 1-(now-visible_until)/0.12)
        else
            opacity = math.min(1,opacity + dt/(restoreAt and 0.33 or 0.075))
        end
        if opacity==1 then restoreAt=nil end
    end
    if (motion and opacity<=0) or
       (not motion and not audio and not paused and not drag and now>visible_until) then
        tipKey,glow = nil,0
        overlay:remove()
        bar_area()
        for id in pairs(slots) do if id~=2 then clear(id) end end
        timer:stop()
        return
    end
    scale = math.min(pw/440, ph/166, math.max(1, ph/670))
    if sprites then scale = math.min(1,pw/360,ph/135) end
    local w,h = pw/scale, ph/scale
    local c, y = w/2, h-35
    local a = assdraw.ass_new()
    local function start(x,yy,color,alpha,align)
        alpha = math.floor(255-(255-(alpha or 0))*opacity+0.5)
        a:new_event(); a:pos(x,yy)
        a:append(string.format("{\\an%d\\bord0\\shad0\\1c&H%s&\\1a&H%02X&}",align or 7,color,alpha or 0))
    end
    local function box(x,yy,width,height,r,color,alpha)
        if width <= 0 then return end
        start(0,0,color,alpha); a:draw_start()
        a:round_rect_cw(x, yy, x+width, yy+height, math.min(width/2,r))
        a:draw_stop()
    end
    local function text(x,yy,value,size,color,align)
        start(x,yy,color,0,align or 5)
        a:append(string.format("{\\fnSegoe UI\\fs%d\\q2}",size))
        a:append(mp.command_native({"escape-ass",value}))
    end
    local function icon(x,yy,shape,color)
        start(x,yy,color or "FFFFFF")
        a:append("{\\p1}"..shape.."{\\p0}")
    end
    local function button(x,width,tip,action,selected)
        local b = {x=x-width/2,w=width,y=y,h=17,tip=tip,action=action}
        if motion then
            b.region,b.center = regions[action],c
            b.h = width/2
        end
        buttons[#buttons+1] = b
        local mx,my = mouse()
        local hot = math.abs(mx-x)<width/2 and math.abs(my-y)<17
        if not sprites and (hot or selected) then box(b.x,y-15,width,30,5,hot and "F6AD4D" or "CA7424",95) end
        return hot
    end
    local function slider(x,yy,width,v,kind)
        buttons[#buttons+1] = {x=x,w=width,y=yy,h=10,slider=kind}
        box(x,yy-3,width,7,3,"B19B83")
        box(x,yy-2,width,5,2,"352112")
        box(x,yy-2,width*v,5,2,"FFD357")
        box(x+width*v-5,yy-5,10,11,5,"FFE8BC")
        box(x+width*v-3,yy-4,6,5,2,"FFFFFF")
    end

    local function put(id,key,x,yy,width,height)
        bitmap(id,key,x*scale,yy*scale,(width or sprites[tostring(key)][2])*scale,
               (height or sprites[tostring(key)][3])*scale)
    end
    buttons = {}
    local duration, pos = number("duration",0), number("time-pos",0)
    if sprites then
        if audio then
            backdrop(pw,ph)
        elseif sprites.smoke then
            a:append(vignette(math.floor(w),math.floor(h)))
        end
        y = h-26
        local wide = w>=547
        local volume = clamp(number("volume",0)/100)
        local played = duration>0 and clamp(pos/duration) or 0
        if audio then
            text(10,15,get("metadata/by-key/title",get("media-title","")),14,"FFFFFF",4)
        end
        local mx,my = mouse()
        local hot = motion and pointer and not drag and region(mx,my,c,y)
        if hot=="." or (pressed and regions[pressed]~=hot) then hot=nil end
        local light = math.abs(mx-c)<22 and math.abs(my-y)<22
        local transport = "transport"
        if motion then
            if hot then transport=(pressed and "down" or "over")..hot end
            if hot=="p" then glow=math.min(1,glow+dt/0.1)
            else glow=math.max(0,glow-dt/0.2) end
            if glow>0 then put(3,"glow",c-27,y-25) else clear(3) end
        elseif light then transport="highlight" end
        buttons[#buttons+1] = {x=w-36,w=36,y=18,h=18,action=playlist,
            tip=label("Playlist","Çalma listesi").."  Ctrl+L"}
        put(5,"go",w-32,4)
        put(1,wide and "bar" or "compact",c-(wide and 279 or 137),y-34)
        put(7,transport,c-101,y-25)
        put(8,paused and "play" or "pause",c-22,y-21)
        put(9,"prev",c-67,y-12)
        put(10,"next",c+18,y-12)
        if focused then
            local x = focused=="next" and c+18 or c-69
            start(0,0,"DBDBDB")
            a:draw_start()
            for dx=0,46,2 do
                a:rect_cw(x+dx,y-13,x+dx+1,y-12)
                a:rect_cw(x+dx+1,y+12,x+dx+2,y+13)
            end
            for dy=-11,11,2 do
                a:rect_cw(x,y+dy,x+1,y+dy+1)
                a:rect_cw(x+47,y+dy-1,x+48,y+dy)
            end
            a:draw_stop()
        end
        put(11,34179,c-99,y-12)
        local speaker = native("mute") and 35244 or volume==0 and 35248
            or volume<0.33 and 35245 or volume<0.66 and 35246 or 35247
        put(12,speaker,c+72,y-12)
        button(c-86,25,label("Stop","Durdur").."  Ctrl+S",stop)
        button(c-44,43,label("Previous","Önceki").."  Ctrl+B",previous)
        button(c+44,43,label("Next","Sonraki").."  Ctrl+F",next_track)
        button(c,44,(paused and label("Play","Oynat") or label("Pause","Duraklat")).."  Ctrl+P",play)
        button(c+84,23,label("Mute","Sessiz").."  F7",mute)
        if wide then
            put(13,shuffled and 34174 or 34175,c-170,y-12)
            put(14,get("loop-playlist")~="no" and 34176 or 34177,c-139,y-12)
            button(c-158,23,label("Shuffle","Karıştır").."  Ctrl+H",shuffle)
            button(c-127,23,label("Repeat","Tekrarla").."  Ctrl+T",repeat_list)
            bitmap(15,"volume",(c+101)*scale,(y-12)*scale,(6+66*volume)*scale,23*scale,0,0,math.floor(6+66*volume),23)
            if motion and drag and drag.slider=="volume" then
                put(16,"volDown",c+101+66*volume,y-12)
            elseif motion and pointer and not pressed and not drag and math.abs(mx-c-141)<=33 and math.abs(my-y)<=11 then
                put(16,"volOver",c+101+66*volume,y-12)
            else put(16,"thumb",c+102+66*volume,y-9) end
            buttons[#buttons+1]={x=c+108,w=66,y=y,h=11,slider="volume"}
        else
            for i=13,16 do clear(i) end
        end
        put(17,native("fullscreen") and 4603 or 4601,w-40,h-47)
        button(w-28,30,label("Full screen","Tam ekran").."  Alt+Enter",fullscreen)
        buttons[#buttons].y=h-35
        local elapsed = clock(pos)
        if #elapsed > 5 and w < 525 then
            text(10,h-84,elapsed,15,"FFFFFF",4)
        else
            text(c-(wide and 203 or 132),y,elapsed,15,"FFFFFF",6)
        end
        local sy = h-65
        buttons[#buttons+1]={x=10,w=w-20,y=sy,h=9,slider="seek"}
        -- Preserve both end caps while extending the original nine-pixel rail.
        local top = (sy-4)*scale
        bitmap(18,"track",0,top,14*scale,9*scale,0,0,14,9)
        bitmap(19,"track",14*scale,top,(w-28)*scale,9*scale,14,0,143,9)
        bitmap(20,"track",(w-14)*scale,top,14*scale,9*scale,157,0,14,9)
        local progress = (w-22)*played
        bitmap(21,"volume",11*scale,(sy-11)*scale,progress*scale,23*scale,12,0,56,23)
        if motion then
            local seeking = drag and drag.slider=="seek"
            local onRail = pointer and not pressed and not drag and mx>=10 and mx<=w-10 and math.abs(my-sy)<=9
            if seeking or onRail or progress>0 then
                put(22,seeking and "seekDown" or onRail and "seekOver" or "seek",3+progress,sy-4)
            else clear(22) end
        elseif progress>=9 then
            put(22,"glint",11+progress-9,sy-1,9,3)
        else
            clear(22)
        end
    else
        if audio and not native("current-tracks/video") and h>236 then
            local mid = (h-80)/2
            for i=0,39 do
                box(0,i*mid/20,w,mid/20+1,0,string.format("%02X%02X%02X",72-i,46-math.floor(i*0.8),22-math.floor(i*0.4)))
            end
            local cy = mid-38
            if h>315 then
                for i,color in ipairs({"0C0602","B1A385","453019","23190F","382819","1E140B"}) do
                    local r = 65-i*2
                    box(c-r,cy-r,r*2,r*2,r,color)
                end
                icon(c-54,cy-54,"m 3 38 b 14 -10 94 -10 105 38 l 70 48 b 65 37 43 37 38 48","70543E")
                icon(c-54,cy-54,"m 7 80 b 26 114 82 114 101 80 l 70 63 b 63 74 45 74 38 63","45311F")
                box(c-32,cy-32,64,64,32,"E2BD76")
                box(c-31,cy-31,62,62,31,"A86117")
                box(c-26,cy-28,52,25,12,"EAA049")
                text(c,cy,"♫",54,"FFFFFF")
            else
                text(c,cy,"♫",48,"FFCC87")
            end
            local function caption(value,yy,size,color)
                value = value:gsub("%s+", " ")
                local max = math.floor((w-44)/(size*0.57))
                local count,cut = 0,nil
                for i in value:gmatch("()[%z\1-\127\194-\244]") do
                    count = count+1
                    if count > max then cut = i; break end
                end
                text(c,yy,cut and value:sub(1,cut-1).."…" or value,size,color)
            end
            caption(get("metadata/by-key/title", get("media-title","")),mid+(h>315 and 55 or 7),26,"FFFFFF")
            caption(get("metadata/by-key/artist",""),mid+(h>315 and 86 or 37),19,"F6D4AC")
        end
        box(0,h-82,w,82,0,"1A1008",25)
        box(0,h-82,w,1,0,"D9BBA1",75)
        for i=0,9 do
            box(0,h-81+i*4.3,w,4.5,0,"A17D59",85+i*12)
        end
        box(0,h-38,w,38,0,"39210D",72)
        slider(16,h-69,w-32,duration>0 and clamp(pos/duration) or 0,"seek")
        text(14,y,clock(pos)..(w>=590 and "  /  "..clock(duration) or ""),18,"FFFFFF",4)
        if w>=660 then
            button(c-162,32,label("Shuffle","Karıştır").."  Ctrl+H",shuffle,shuffled)
            icon(c-171,y-7,"m 0 2 l 4 2 13 12 14 12 14 9 19 13 14 17 14 14 12 14 3 4 0 4 m 0 12 l 3 12 6 9 7 11 4 14 0 14 m 8 5 l 12 1 14 1 14 0 19 3 14 7 14 4 13 4 10 7")
            button(c-128,32,label("Repeat","Tekrarla").."  Ctrl+T",repeat_list,get("loop-playlist")~="no")
            icon(c-138,y-8,"m 0 9 l 0 6 b 0 3 2 2 5 2 l 13 2 13 0 19 3 13 7 13 4 5 4 b 3 4 2 5 2 7 l 2 9 m 20 7 l 20 10 b 20 13 18 14 15 14 l 7 14 7 16 1 13 7 9 7 12 15 12 b 17 12 18 11 18 9 l 18 7")
        end
        button(c-88,30,label("Stop","Durdur").."  Ctrl+S",stop)
        box(c-94,y-6,12,12,1,"FFFFFF")
        box(c-70,y-17,140,34,17,"C0A483")
        box(c-69,y-16,138,32,16,"35200E")
        box(c-68,y-15,136,15,7,"795B40")
        button(c-47,36,label("Previous","Önceki").."  Ctrl+B",previous)
        icon(c-56,y-6,"m 0 0 l 3 0 3 12 0 12 m 3 6 l 11 0 11 6 19 0 19 12 11 6 11 12")
        button(c+47,36,label("Next","Sonraki").."  Ctrl+F",next_track)
        icon(c+37,y-6,"m 0 0 l 8 6 8 0 16 6 8 12 8 6 0 12 m 16 0 l 19 0 19 12 16 12")
        local hot = button(c,54,paused and label("Play","Oynat").."  Ctrl+P" or label("Pause","Duraklat").."  Ctrl+P",play)
        for i,color in ipairs({"100904","FFF6DF","B39977","804009",hot and "FFAE29" or "DF6904"}) do
            local r = 28-i
            box(c-r,y-r,r*2,r*2,r,color)
        end
        icon(c-22,y-22,"m 1 17 b 5 -5 39 -5 43 17 b 38 25 6 25 1 17","FFA953")
        icon(c-22,y-22,"m 5 13 b 10 -1 34 -1 39 13 b 34 8 10 8 5 13","FFE0A4")
        icon(c-22,y-22,"m 3 30 b 11 40 33 40 41 30 b 35 47 9 47 3 30","FFE944")
        if paused then icon(c-7,y-11,"m 0 0 l 18 11 0 22")
        else box(c-8,y-10,6,20,1,"FFFFFF"); box(c+2,y-10,6,20,1,"FFFFFF") end
        button(c+91,30,label("Mute","Sessiz").."  F7",mute)
        icon(c+80,y-8,"m 0 5 l 5 5 11 0 11 16 5 11 0 11")
        icon(c+93,y-6,native("mute") and "m 0 3 l 2 3 4 5 6 3 8 3 5 6 8 9 6 9 4 7 2 9 0 9 3 6"
            or "m 0 3 b 3 5 3 7 0 9 l 1 10 b 5 8 5 4 1 2 m 3 1 b 8 4 8 8 3 11 l 4 12 b 10 8 10 4 4 0")
        slider(c+111,y,math.min(85,c-163),clamp(number("volume",0)/100),"volume")
        if w >= 600 then
            button(w-66,32,label("Playlist","Çalma listesi").."  Ctrl+L",playlist)
            for i=-1,1 do box(w-75,y+i*5-1,3,2,0,"FFFFFF"); box(w-70,y+i*5-1,13,2,0,"FFFFFF") end
        end
        button(w-25,34,label("Full screen","Tam ekran").."  Alt+Enter",fullscreen)
        icon(w-35,y-8,"m 0 0 l 8 0 8 2 2 2 2 6 0 6 m 12 0 l 20 0 20 6 18 6 18 2 12 2 m 0 10 l 2 10 2 14 8 14 8 16 0 16 m 18 10 l 20 10 20 16 12 16 12 14 18 14")
    end
    local hover = drag or (pointer and hit())
    if motion then
        -- Lower overlay IDs sit behind the glyphs, above the glass.
        if pressed and (not hover or hover.action~=pressed) then hover=nil end
        if hover and hover.action and not hover.region then
            local state = pressed and "pressed" or "hot"
            if hover.action==playlist then
                put(4,state,w-31,5)
                clear(6)
            else
                put(6,state,hover.x+hover.w/2-11.5,hover.y-11)
                clear(4)
            end
        else
            clear(4)
            clear(6)
        end
    end
    local key = hover and (hover.slider or hover.action)
    if tipKey~=key then tipKey,tipSince=key,now end
    if hover and (not motion or hover.slider or (not pressed and now-tipSince>0.55)) then
        local tip = hover.tip
        if hover.slider then
            local ratio = clamp((mouse()-hover.x)/hover.w)
            tip = hover.slider=="seek" and clock(ratio*duration) or math.floor(100*ratio).."%"
        end
        local x = math.max(104,math.min(w-104,mouse()))
        if motion then
            local ty = hover.action==playlist and 49 or h-97
            local width = math.min(208,20+7*#tip)
            box(x-width/2,ty-12,width,24,3,"746855")
            box(x-width/2+1,ty-11,width-2,22,2,"FBF4ED")
            box(x-width/2+1,ty-11,width-2,10,2,"FFFFFF",70)
            text(x,ty,tip,14,"191919")
        else
            box(x-100,h-117,200,28,5,"231509",15)
            text(x,h-103,tip,16,"FFFFFF")
        end
    end
    if not enabled or overlay.res_x~=w or overlay.res_y~=h or overlay.data~=a.text then
        overlay.res_x,overlay.res_y,overlay.data = w,h,a.text
        overlay:update()
    end
    bar_area(pw,ph,h-82)
    local animating = (opacity>0 and opacity<1) or (glow>0 and glow<1)
    timer.timeout = (animating or drag) and 1/60 or 0.05
end
timer = mp.add_periodic_timer(1/60, function()
    if drag then
        local x = mouse()
        if x ~= drag.last then adjust(drag,false); drag.last = x end
    end
    draw()
end)
