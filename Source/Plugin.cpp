#include <juce_audio_utils/juce_audio_utils.h>
#include "Engine.h"
#include "Presets.h"
static const char* rxNames[rNum]={"CORE","RHYTHM","PITCH","MORPH","CUTOFF","RESO","CHAOS","SPEED","LENGTH","CRUSH","DOWNSAMPLE","RING MOD","COMB","SPACE","SMOOTH","VOLUME"};
static const int rxCount=(int)std::size(rxPresets);
static juce::String rxText(int i,float x){
    auto pick=[x](juce::StringArray c){ return c[RxCore::pick(x,c.size())]; };
    if(i==rEngine) return pick({"Zap","Voice","Metal","Data","Bleep","String","Fold","Sync"});
    if(i==rRhythm) return pick({"Drone","16ths","Stutter","Euclid","Bounce","Broken","Triplet","Offbeat"});
    if(i==rRate) return pick({"x0.25","x0.5","x1","x1.5","x2","x4"});
    return juce::String(juce::roundToInt(x*100));
}
struct Robotoxin : juce::AudioProcessor {
    juce::AudioProcessorValueTreeState state; RxCore core; std::atomic<float>* raw[rNum]; int program=0;
    std::atomic<float> scope[256]={}; int scopePos=0, scopeSkip=0;
    static juce::AudioProcessorValueTreeState::ParameterLayout layout(){
        juce::AudioProcessorValueTreeState::ParameterLayout l;
        for(int i=0;i<rNum;++i) l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"p"+juce::String(i),1},rxNames[i],
            juce::NormalisableRange<float>(0,1),rxPresets[0].v[i]/100.f,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction([i](float x,int){return rxText(i,x);})));
        return l;
    }
    Robotoxin():AudioProcessor(BusesProperties().withOutput("Out",juce::AudioChannelSet::stereo(),true)),state(*this,nullptr,"Robotoxin",layout()){
        for(int i=0;i<rNum;++i) raw[i]=state.getRawParameterValue("p"+juce::String(i));
    }
    void prepareToPlay(double sr,int) override { core.prepare(sr); }
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>& buf,juce::MidiBuffer& midi) override {
        juce::ScopedNoDenormals nd; buf.clear();
        for(int i=0;i<rNum;++i) core.p[i]=raw[i]->load();
        double bpm=190;
        if(auto* h=getPlayHead()) if(auto pos=h->getPosition()){
            if(auto b=pos->getBpm()) bpm=*b;
            if(pos->getIsPlaying()) if(auto q=pos->getPpqPosition()) core.beat=*q;
        }
        auto it=midi.begin();
        for(int n=0;n<buf.getNumSamples();++n){
            for(;it!=midi.end()&&(*it).samplePosition<=n;++it){ auto m=(*it).getMessage();
                if(m.isNoteOn()) core.noteOn(m.getNoteNumber()); else if(m.isNoteOff()) core.noteOff(m.getNoteNumber());
                else if(m.isAllNotesOff()||m.isAllSoundOff()) core.reset(); }
            float y=core.process((float)bpm);
            for(int c=0;c<buf.getNumChannels();++c) buf.setSample(c,n,y);
            if(++scopeSkip>=16){ scopeSkip=0; scope[scopePos]=y; scopePos=(scopePos+1)%256; }
        }
    }
    int getNumPrograms() override { return rxCount; }
    int getCurrentProgram() override { return program; }
    void setCurrentProgram(int n) override { program=juce::jlimit(0,rxCount-1,n);
        for(int i=0;i<rNum;++i) state.getParameter("p"+juce::String(i))->setValueNotifyingHost(rxPresets[program].v[i]/100.f); }
    const juce::String getProgramName(int n) override { return rxPresets[n].name; }
    void changeProgramName(int,const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock& d) override { auto s=state.copyState(); s.setProperty("program",program,nullptr); if(auto x=s.createXml()) copyXmlToBinary(*x,d); }
    void setStateInformation(const void* d,int n) override { if(auto x=getXmlFromBinary(d,n)){ auto s=juce::ValueTree::fromXml(*x); program=s.getProperty("program",0); state.replaceState(s); } }
    const juce::String getName() const override { return "Robotoxin"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 3; }
    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;
};
struct RxLook : juce::LookAndFeel_V4 {
    void drawRotarySlider(juce::Graphics& g,int x,int y,int w,int h,float pos,float a0,float a1,juce::Slider& s) override {
        float cx=x+w*0.5f, cy=y+h*0.5f, r=juce::jmin(w,h)*0.42f, a=a0+pos*(a1-a0);
        auto col=s.findColour(juce::Slider::rotarySliderFillColourId);
        juce::Path back, arc, hex;
        back.addCentredArc(cx,cy,r,r,0,a0,a1,true); arc.addCentredArc(cx,cy,r,r,0,a0,a,true);
        g.setColour(juce::Colour(0xff2a1446)); g.strokePath(back,juce::PathStrokeType(6));
        g.setColour(col); g.strokePath(arc,juce::PathStrokeType(6));
        hex.addPolygon({cx,cy},6,r*0.68f,a);
        g.setColour(col.withAlpha(0.3f)); g.fillPath(hex); g.setColour(col); g.strokePath(hex,juce::PathStrokeType(1.5f));
        g.drawLine(cx,cy,cx+std::sin(a)*r*0.68f,cy-std::cos(a)*r*0.68f,3);
    }
};
struct RxEditor : juce::AudioProcessorEditor, private juce::Timer {
    Robotoxin& pr; RxLook look; float hue=0;
    juce::Slider k[rNum]; juce::Label lab[rNum]; juce::OwnedArray<juce::TextButton> tiles;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att[rNum];
    RxEditor(Robotoxin& p):AudioProcessorEditor(p),pr(p){
        for(int i=0;i<rNum;++i){
            k[i].setLookAndFeel(&look); k[i].setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            k[i].setTextBoxStyle(juce::Slider::TextBoxBelow,true,80,16);
            k[i].setColour(juce::Slider::rotarySliderFillColourId,juce::Colour::fromHSV(i/16.f,0.85f,1.f,1.f));
            lab[i].setText(rxNames[i],juce::dontSendNotification); lab[i].setJustificationType(juce::Justification::centred);
            addAndMakeVisible(k[i]); addAndMakeVisible(lab[i]);
            att[i]=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(pr.state,"p"+juce::String(i),k[i]);
        }
        for(int i=0;i<rxCount;++i){ auto* b=tiles.add(new juce::TextButton(rxPresets[i].name));
            auto col=juce::Colour::fromHSV((i/5)/8.f,0.8f,0.55f,1.f);
            b->setColour(juce::TextButton::buttonColourId,col); b->setColour(juce::TextButton::buttonOnColourId,juce::Colours::white);
            b->setColour(juce::TextButton::textColourOnId,juce::Colours::black);
            b->onClick=[this,i]{ pr.setCurrentProgram(i); }; addAndMakeVisible(b); }
        setSize(800,640); startTimerHz(30);
    }
    ~RxEditor() override { for(auto& s:k) s.setLookAndFeel(nullptr); }
    void timerCallback() override { hue=std::fmod(hue+0.006f,1.f);
        for(int i=0;i<tiles.size();++i) tiles[i]->setToggleState(i==pr.program,juce::dontSendNotification);
        repaint(0,0,getWidth(),170); }
    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colour(0xff0d0221));
        auto col=juce::Colour::fromHSV(hue,0.9f,1.f,1.f);
        juce::Path ring;
        for(int i=0;i<=256;++i){ float a=i/256.f*6.2831853f, r=52+pr.scope[i%256].load()*40;
            float x=400+std::sin(a)*r*2.2f, y=88+std::cos(a)*r;
            if(i==0) ring.startNewSubPath(x,y); else ring.lineTo(x,y); }
        for(int j=1;j<6;++j){ g.setColour(juce::Colour::fromHSV(std::fmod(hue+j*0.12f,1.f),0.8f,1.f,0.25f)); g.drawEllipse(400-j*75.f,88-j*14.f,j*150.f,j*28.f,1.5f); }
        g.setColour(col); g.strokePath(ring,juce::PathStrokeType(2.5f));
        g.setFont(34.f); g.drawText("ROBOTOXIN",0,70,800,36,juce::Justification::centred);
    }
    void resized() override {
        for(int i=0;i<rNum;++i){ int x=(i%8)*100, y=170+(i/8)*112; lab[i].setBounds(x,y,100,16); k[i].setBounds(x+5,y+16,90,92); }
        for(int i=0;i<tiles.size();++i) tiles[i]->setBounds(4+(i/5)*99,400+(i%5)*47,96,43);
    }
};
juce::AudioProcessorEditor* Robotoxin::createEditor(){ return new RxEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(){ return new Robotoxin(); }
