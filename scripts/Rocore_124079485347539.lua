CFG={}
CFG.ESP=true
CFG.EspKey=Enum.KeyCode.RightShift
CFG.MaxDist=1500
CFG.TeamCheck=true
Players=game:GetService("Players")
RunService=game:GetService("RunService")
UIS=game:GetService("UserInputService")
LP=Players.LocalPlayer
Cam=workspace.CurrentCamera
EspOn=true
Targets={}
Widgets={}
Gui=nil
Seen=0
ColP=Color3.fromRGB(255,70,70)
ColB=Color3.fromRGB(255,170,40)
function alive(m)
 local h=m and m:FindFirstChildOfClass("Humanoid")
 return h and h.Health>0
end
function getPart(m)
 local h=m and m:FindFirstChild("Head")
 if h and h:IsA("BasePart") then return h end
 return m and m:FindFirstChild("HumanoidRootPart")
end
function teamName(o)
 if not o then return nil end
 local t=o:GetAttribute("Team") or o:GetAttribute("team")
 if t then return tostring(t) end
end
function isEnemy(p)
 if p==LP then return nil end
 local ch=p.Character
 if not ch then return nil end
 if CFG.TeamCheck and LP.Team then
  if not p.Team or p.Team==LP.Team then return nil end
 end
 return ch
end
function addPlayer(t,p)
 local ch=isEnemy(p)
 if ch and alive(ch) then t[#t+1]={model=ch,name=p.Name} end
end
function npcAlive(m)
 return m:IsA("Model") and alive(m)
end
function npcTeam(m)
 local tm=teamName(m)
 if tm then return tm end
 return teamName(m:FindFirstChildOfClass("Humanoid"))
end
function npcEnemy(m)
 if not npcAlive(m) then return false end
 return npcEnemyTeam(m)
end
function npcEnemyTeam(m)
 if not CFG.TeamCheck or not LP.Team then return true end
 local tm=npcTeam(m)
 return tm and tm~=LP.Team.Name
end
function addNpc(t,m)
 if npcEnemy(m) then t[#t+1]={model=m,name=m.Name,bot=true} end
end
function npcs()
 return workspace:FindFirstChild("Npcs")
end
function addNpcs(t)
 local f=npcs()
 if not f then return end
 for _,m in ipairs(f:GetChildren()) do addNpc(t,m) end
end
function collect()
 local t={}
 for _,p in ipairs(Players:GetPlayers()) do addPlayer(t,p) end
 addWorld(t)
 return t
end
function basePos(x)
 if x and x:IsA("BasePart") then return x.Position end
end
function headPos(m)
 local p=basePos(m and m:FindFirstChild("Head"))
 if p then return p end
 return rootHead(m)
end
function upPos(r)
 return r+Vector3.new(0,1.5,0)
end
function rootHead(m)
 local r=basePos(m and m:FindFirstChild("HumanoidRootPart"))
 if r then return upPos(r) end
 return Vector3.new()
end
function rootPos(m)
 local r=m and m:FindFirstChild("HumanoidRootPart")
 return r and r.Position or headPos(m)
end
function topPt(m)
 return Cam:WorldToViewportPoint(headPos(m)+Vector3.new(0,0.6,0))
end
function botPt(m)
 return Cam:WorldToViewportPoint(rootPos(m)-Vector3.new(0,2.9,0))
end
function boxCoords(m)
 local tp=topPt(m)
 local bp=botPt(m)
 if tp.Z>0 and bp.Z>0 then return tp,bp end
end
function mkFrame(cls)
 local f=Instance.new(cls)
 f.BorderSizePixel=0
 f.Visible=false
 f.Parent=Gui
 return f
end
function addStroke(b)
 local s=Instance.new("UIStroke")
 s.Thickness=1.5
 s.Parent=b
 return s
end
function addBox(w)
 local b=mkFrame("Frame")
 b.BackgroundTransparency=1
 w.box=b
 w.stroke=addStroke(b)
end
function hpBgFrame()
 local g=mkFrame("Frame")
 g.BackgroundColor3=Color3.fromRGB(25,25,25)
 g.BackgroundTransparency=0.25
 return g
end
function hpFillFrame()
 local f=mkFrame("Frame")
 f.BackgroundColor3=Color3.fromRGB(0,230,80)
 return f
end
function addHp(w)
 w.hpBg=hpBgFrame()
 w.hpFill=hpFillFrame()
end
function labelBase(l)
 l.BackgroundTransparency=1
 l.Visible=false
 l.TextColor3=Color3.fromRGB(255,255,255)
 l.TextSize=14
end
function labelFont(l)
 l.TextStrokeTransparency=0.4
 l.Font=Enum.Font.SourceSansBold
end
function addLabel(w)
 local l=Instance.new("TextLabel")
 labelBase(l)
 labelFont(l)
 w.label=l
end
function makeBox()
 local w={}
 addBox(w)
 addHp(w)
 addLabel(w)
 w.label.Parent=Gui
 return w
end
function setVis(w,v)
 w.box.Visible=v
 w.label.Visible=v
 w.hpBg.Visible=v
 w.hpFill.Visible=v
end
function hideAll()
 for _,w in pairs(Widgets) do setVis(w,false) end
end
function styleW(w,bot)
 local c=ColP
 if bot then c=ColB end
 w.stroke.Color=c
 w.label.TextColor3=c
end
function getWidget(t)
 local w=Widgets[t.model]
 if not w then w=makeBox() Widgets[t.model]=w end
 styleW(w,t.bot)
 return w
end
function onScreen(tp,wd,h)
 local vp=Cam.ViewportSize
 return tp.X>-wd and tp.X<vp.X+wd and tp.Y>-h and tp.Y<vp.Y+h
end
function boxPos(w,tp,wd)
 w.box.Position=UDim2.new(0,tp.X-wd/2,0,tp.Y)
end
function boxSizeProp(w,wd,h)
 w.box.Size=UDim2.new(0,wd,0,h)
end
function labelPos(w,tp)
 w.label.Position=UDim2.new(0,tp.X-100,0,tp.Y-20)
end
function labelSizeProp(w)
 w.label.Size=UDim2.new(0,200,0,18)
end
function putLabel(w,tp)
 labelPos(w,tp)
 labelSizeProp(w)
end
function putBox(w,tp,wd,h)
 boxPos(w,tp,wd)
 boxSizeProp(w,wd,h)
 putLabel(w,tp)
end
function placeBox(w,tp,wd,h)
 local v=onScreen(tp,wd,h)
 setVis(w,v)
 if not v then return false end
 putBox(w,tp,wd,h)
 return true
end
function hpRatio(hp)
 return math.clamp(hp.Health/math.max(hp.MaxHealth,1),0,1)
end
function drawHpBg(w,tp,h,x)
 w.hpBg.Position=UDim2.new(0,x,0,tp.Y)
 w.hpBg.Size=UDim2.new(0,4,0,h)
end
function hpFillPos(w,tp,h,fh,x)
 w.hpFill.Position=UDim2.new(0,x,0,tp.Y+h-fh)
end
function hpFillSize(w,fh)
 w.hpFill.Size=UDim2.new(0,4,0,fh)
 w.hpFill.Visible=fh>0
end
function drawHpFill(w,tp,h,fh,x)
 hpFillPos(w,tp,h,fh,x)
 hpFillSize(w,fh)
end
function hpFillH(hp,h)
 return h*hpRatio(hp)
end
function hpBarX(tp,wd)
 return tp.X-wd/2-8
end
function drawHpParts(w,tp,hp,h,x)
 drawHpBg(w,tp,h,x)
 drawHpFill(w,tp,h,hpFillH(hp,h),x)
end
function drawHp(w,tp,hp,wd,h)
 drawHpParts(w,tp,hp,h,hpBarX(tp,wd))
end
function distTo(part)
 return (part.Position-Cam.CFrame.Position).Magnitude
end
function setLabel(w,t,hp,part)
 local d=math.floor(distTo(part)+0.5)
 w.label.Text=t.name.." "..d.."m"
end
function validPart(t)
 local p=getPart(t.model)
 if p and alive(t.model) then return p end
end
function inRange(t)
 local p=validPart(t)
 if p and distTo(p)<=CFG.MaxDist then return p end
end
function boxSize(tp,bp)
 local h=math.abs(bp.Y-tp.Y)
 return h,math.clamp(h*0.45,12,220)
end
function targetCoords(t)
 local tp,bp=boxCoords(t.model)
 if tp then local h,wd=boxSize(tp,bp) return tp,wd,h end
end
function targetWidget(t)
 local tp,wd,h=targetCoords(t)
 if not tp then return end
 local w=getWidget(t)
 if placeBox(w,tp,wd,h) then return w,tp,wd,h end
end
function drawTarget(t,hp,p)
 local w,tp,wd,h=targetWidget(t)
 if w then setLabel(w,t,hp,p) drawHp(w,tp,hp,wd,h) end
end
function espOne(t)
 local hp=t.model:FindFirstChildOfClass("Humanoid")
 local p=hp and inRange(t)
 if p then drawTarget(t,hp,p) end
end
function espUpdate()
 hideAll()
 for _,t in ipairs(Targets) do espOne(t) end
end
function onInput(i,gp)
 if gp then return end
 if i.KeyCode==CFG.EspKey then EspOn=not EspOn end
end
function updateCam()
 if Cam~=workspace.CurrentCamera then Cam=workspace.CurrentCamera end
end
function active()
 return CFG.ESP and EspOn and Gui
end
function markPart(t)
 local p=getPart(t.model)
 print("[RX] T",t.name,p and p.Name or "nil")
end
function markDist(t)
 local p=getPart(t.model)
 print("[RX] D",p and distTo(p) or -1)
end
function markTP(t)
 print("[RX] TP",topPt(t.model))
end
function markOne(t)
 markPart(t)
 markDist(t)
 markTP(t)
end
function markPlayers()
 for _,t in ipairs(Targets) do markOne(t) end
end
function markStart()
 Seen=1
 print("[RX] targets",#Targets)
end
function markTargets()
 markStart()
 markPlayers()
end
function logTargets()
 if #Targets>0 and Seen==0 then markTargets() end
end
function updateTargets()
 Targets=collect()
 logTargets()
end
function drawActive()
 if active() then espUpdate() else hideAll() end
end
function drawAll()
 updateTargets()
 setStat()
 drawActive()
end
function onFrame()
 updateCam()
 if Cam then drawAll() end
end
function armColor(m)
 local a=m and m:FindFirstChild("TeamArmband")
 if not a then return nil end
 local h=a:FindFirstChild("Handle")
 return h and h.Color
end
function sameTeam(m)
 local c=armColor(LP.Character)
 if not c then return false end
 local b=armColor(m)
 return b~=nil and c==b
end
function worldName(m,h)
 local n=h.DisplayName
 if n=="" then n=m.Name end
 return n
end
function isWorldEnemy(m,h)
 if not h then return false end
 return h.Health>0 and not sameTeam(m)
end
function addEntry(t,m,h)
 t[#t+1]={model=m,name=worldName(m,h)}
end
function worldAdd(t,m)
 local h=m:FindFirstChildOfClass("Humanoid")
 if isWorldEnemy(m,h) then addEntry(t,m,h) end
end
function addWorldOne(t,m)
 if m==LP.Character or not m:IsA("Model") then return end
 worldAdd(t,m)
end
function addWorld(t)
 for _,m in ipairs(workspace:GetChildren()) do addWorldOne(t,m) end
end
function statLook(l)
 l.BackgroundTransparency=1
 l.TextColor3=Color3.fromRGB(255,220,80)
end
function statPlace(l)
 l.Position=UDim2.new(0,8,0,8)
 l.Size=UDim2.new(0,240,0,20)
end
function statBox(l)
 l.TextSize=14
 l.Text="RX"
 l.Parent=Gui
 statPlace(l)
end
function mkStat()
 local l=Instance.new("TextLabel")
 statLook(l)
 statBox(l)
 return l
end
function setStat()
 if Stat then Stat.Text="RX targets "..#Targets.." "..tostring(EspOn) end
end
UIS.InputBegan:Connect(onInput)
Gui=Instance.new("ScreenGui")
Gui.Name="RX"
Gui.ResetOnSpawn=false
Gui.IgnoreGuiInset=true
GuiOK=false
CG=game:GetService("CoreGui")
if CG then GuiOK=pcall(function() Gui.Parent=CG end) end
if not GuiOK then Gui.Parent=LP:WaitForChild("PlayerGui") end
Stat=mkStat()
RunService.RenderStepped:Connect(onFrame)
print("[RX] ESP loaded; RightShift toggle")
