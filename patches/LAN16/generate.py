"""Generate the portable LAN pair and optionally stage local audio copies."""
import json
from pathlib import Path
from uuid import uuid5, NAMESPACE_URL
import argparse

here = Path(__file__).resolve().parent
key = json.loads((here / "signal cult.vcvm").read_bytes())
red, yellow, green, blue = key["data"]["cableColors"][:4]
time, sound = "#ffe593", "#ffba97"
versions = {"Core":"2.6.6", "Fundamental":"2.6.4", "Bogaudio":"2.6.47",
            "SignalCultRack":json.loads((here.parents[1] / 'plugin.json').read_text('utf8'))['version'], "Stoermelder-P1":"2.7.0"}

def identity(role, kind):
    return uuid5(NAMESPACE_URL, f"https://rewired.github.io/signal-cult-link-vcv/lan16/{role}/{kind}").hex

def build(role, personal):
    peer = "B" if role == "A" else "A"
    modules = [dict(key, id=1, pos=[0,0])]
    cables, labels = [], []
    x, row = 4, 0

    def add(mid, slug, hp, text, params=(), data=None, plugin="Fundamental", color=time):
        nonlocal x
        m = dict(id=mid, plugin=plugin, model=slug, version=versions[plugin], pos=[x,row],
                 params=[dict(id=i,value=float(v)) for i,v in enumerate(params) if v is not None])
        if data is not None:
            m["data"] = data
        modules.append(m)
        x += hp
        if text:
            w = min(15.0*hp-3.0, 9.0*len(text)+12.0)
            labels.append(dict(moduleId=mid, text=text, x=(hp*15-w)/2, y=1.0,
                               width=w, size=13.0, angle=0.0, skew=0.0, color=color,
                               fontColor="#121216", opacity=1.0, font=0))

    def wire(src, out, dst, port, color):
        assert not any(c["inputModuleId"]==dst and c["inputId"]==port for c in cables)
        cables.append(dict(id=len(cables)+1, outputModuleId=src, outputId=out,
                           inputModuleId=dst, inputId=port, color=color))

    add(2,"Session",14,f"PC {role}  RUN / RST",[0,0,0,0,0],
        dict(artistId=identity(role,"artist"),artist=f"PC {role}",accent="blue"),"SignalCultRack")
    # 16 semitones, in opposite directions. The same vector sets the LFO rates.
    direction = 1 if role=="A" else -1
    add(3,"Bogaudio-PolyCon",8,"Pitch "+role,[16]+[direction*(i-8)/120 for i in range(16)],
        dict(range_offset=0.0,range_scale=10.0),"Bogaudio")
    add(4,"LFO",9,"Waves "+role,[0,0,0,1,None,0.5])
    wire(3,0,4,0,yellow)
    wire(2,5,4,2,blue)
    add(5,"Gates",5,"Edges")
    wire(4,3,5,1,blue)
    for mid, label, src, out, color in [(6,"CV",4,0,green),(7,"Gate",4,3,blue),(8,"Trig",5,1,blue)]:
        add(mid,"VCA-1",3,label,[1,1])
        wire(2,2,mid,0,blue)
        wire(src,out,mid,1,color)
    channels = [dict(name=n,type=t) for n,t in zip(
        ["Waves","Pitch","Gates","Triggers","Spare 5","Spare 6","Spare 7","Spare 8"],[0,3,2,1,0,0,0,0])]
    add(9,"Send",12,f"TX {role} to {peer}",data=dict(id=identity(role,"bank"),
        name=f"From {role}",channels=channels),plugin="SignalCultRack")
    routes = [dict(ch,artistId=identity(peer,"artist"),sendId=identity(peer,"bank"),
                   channel=i,artist=f"PC {peer}",send=f"From {peer}") for i,ch in enumerate(channels[:4])]
    add(10,"Receive",12,f"RX from {peer}",data=dict(routes=routes+[None]*4,muteMask=0),plugin="SignalCultRack")
    add(11,"Gates",5,"Flash",[-3.321928])
    wire(10,3,11,1,blue)
    for i,(src,label,color) in enumerate([(6,"R CV",green),(3,"R V",yellow),(7,"R G",blue),(8,"R T",blue)]):
        wire(src,0,9,i,color)
        add(12+i,"Viz",3,label)
        wire(11 if i==3 else 10,4 if i==3 else i,12+i,0,color)

    x,row = 4,1
    targets = {1:2,6:4,7:10,8:13,9:24,10:26}
    points = [dict(moduleId=targets.get(i,-1),zoom=-0.2) for i in range(1,11)]
    add(621,"Goto",3,None,data=dict(centerModule=1,ignoreZoom=False,smoothTransition=True,
        triggerMode=0,jumpPoints=points),plugin="Stoermelder-P1")
    add(620,"Glue",3,None,data=dict(labels=labels,skewLabels=False,cableLabels=[]),plugin="Stoermelder-P1")
    for i,(label,color) in enumerate(zip(["CV / Pitch","Gate / Flash"],[green,blue])):
        add(24+i,"Scope",13,label,[0,-6 if i else 0,0 if i else 2,-3 if i else 0,-1,0,0,0])
        wire(20+i*2,0,24+i,0,color)
        wire(21+i*2,0,24+i,1,yellow if not i else blue)
    for i,(label,color) in enumerate(zip(["CV tap","V tap","G tap","T tap"],[green,yellow,blue,blue])):
        add(20+i,"Split",5,label)
        wire(11 if i==3 else 10,4 if i==3 else i,20+i,0,color)
    add(26,"VCO",9,"RX tone",[None,None,0],color=sound)
    add(27,"ADSR",9,"RX env",[0.24,0.25,0.7,0.27],color=sound)
    add(28,"VCA-1",3,"Vol",[0.12,1],color=sound)
    audio = dict(driver=6,deviceName="Line (Steinberg UR816C)",sampleRate=48000.0,
                 blockSize=256,inputOffset=0,outputOffset=0) if personal else {}
    add(29,"AudioInterface2",5,"Listen",[0],dict(audio=audio),"Core",sound)
    wire(21,0,26,0,yellow)
    wire(22,0,27,4,blue)
    wire(26,0,28,1,red)
    wire(27,0,28,0,green)
    for port in (0,1):
        wire(28,0,29,port,red)
    return dict(version="2.6.6",zoom=-0.25,gridOffset=[-1.0,-0.1],modules=modules,cables=cables)

if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("--personal-stage",type=Path)
    args=parser.parse_args()
    for role in "AB":
        for personal,folder in [(False,here),(True,args.personal_stage)]:
            if folder:
                folder.mkdir(parents=True,exist_ok=True)
                (folder/f"LAN16 - PC {role}.vcv").write_text(json.dumps(build(role,personal),indent=2)+"\n",encoding="utf-8")
