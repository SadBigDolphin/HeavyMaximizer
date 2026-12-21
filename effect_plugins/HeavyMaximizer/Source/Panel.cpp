#include "Processor.h"
#include "HeavyArt.h"

namespace heavy {
using namespace juce;
namespace {
const Colour paper(0xfff3e9e2), rose(0xfff0959e), ink(0xff110f12), ash(0xffc8bcbc);
constexpr int width=1000,height=682;
Font face(float size,bool serif=false,float track=0.f) {
    return Font(FontOptions(serif?"Georgia":"Consolas",size,Font::plain)).withExtraKerningFactor(track);
}
void label(Graphics& g,const String& s,Rectangle<int> b,Font f,Colour colour=paper,int align=Justification::centred) {
    g.setFont(f); g.setColour(colour); g.drawText(s,b,align,false);
}
struct Theme final:LookAndFeel_V4 {
    Theme() {
        setColour(Slider::textBoxTextColourId,paper);
        setColour(Slider::textBoxOutlineColourId,Colours::transparentBlack);
        setColour(Slider::textBoxHighlightColourId,rose.withAlpha(.4f));
        setColour(ComboBox::backgroundColourId,ink);
        setColour(ComboBox::outlineColourId,ash.withAlpha(.45f));
        setColour(PopupMenu::backgroundColourId,ink);
        setColour(PopupMenu::highlightedBackgroundColourId,Colour(0xff663c44));
    }
    Label* createSliderTextBox(Slider& slider) override {
        auto* l=LookAndFeel_V4::createSliderTextBox(slider);
        l->setFont(face(slider.isRotary()?22.f:16.f));
        return l;
    }
    void drawButtonBackground(Graphics& g,Button& b,const Colour&,bool over,bool down) override {
        auto r=b.getLocalBounds().toFloat().reduced(.5f);
        g.setColour(b.getToggleState()?rose:over||down?Colour(0xff50373e):ink.withAlpha(.77f));
        g.fillRect(r);
        g.setColour(b.getToggleState()?rose:ash.withAlpha(.53f));
        g.drawRect(r,1);
    }
    void drawButtonText(Graphics& g,TextButton& b,bool,bool) override {
        label(g,b.getButtonText(),b.getLocalBounds(),face(14,false,.06f),b.getToggleState()?ink:paper);
    }
    void drawLinearSlider(Graphics& g,int x,int y,int w,int h,float pos,float,float,
                          Slider::SliderStyle,Slider&) override {
        float mid=y+h*.5f;
        g.setColour(ash.withAlpha(.36f)); g.fillRect(float(x),mid-1,float(w),2.f);
        g.setColour(rose); g.fillRect(float(x),mid-1.f,pos-x,2.f);
        Path diamond; diamond.addStar({pos,mid},4,3.f,6.f); g.fillPath(diamond);
    }
    void drawRotarySlider(Graphics& g,int x,int y,int w,int h,float p,float start,float end,Slider& slider) override {
        juce::Point<float> centre(x+w*.5f,y+h*.5f);
        float r=std::min(w,h)*.5f-14, a=start+(end-start)*p;
        Colour colour=slider.getName()=="character" ? rose : paper;
        auto pt=[&](float radius,float angle){return centre.getPointOnCircumference(radius,angle);};
        for(int i=0;i<=60;++i) {
            float theta=std::lerp(start,end,i/60.f);
            g.setColour((i<=60*p?colour:ash).withAlpha(i<=60*p?.95f:.45f));
            g.drawLine({pt(r+6,theta),pt(r+(i%5==0?14:9),theta)},i%5==0?1.5f:.85f);
        }
        Path arc;
        arc.addCentredArc(centre.x,centre.y,r+2,r+2,0,start,a,true);
        g.setColour(colour); g.strokePath(arc,PathStrokeType(2.2f));
        auto disc=Rectangle<float>(r*2,r*2).withCentre(centre);
        g.setGradientFill(ColourGradient(Colour(0xff575053),centre.x,centre.y-r,
                                         Colour(0xff0e0c0f),centre.x,centre.y+r,false));
        g.fillEllipse(disc);
        g.setGradientFill(ColourGradient(Colour(0xff29262a),centre.x,centre.y-r,
                                         Colour(0xff100f12),centre.x,centre.y+r,false));
        g.fillEllipse(disc.reduced(2));
        g.setColour(ash.withAlpha(.16f)); g.drawEllipse(disc.reduced(7),1.f);
        g.setColour(colour); g.drawLine({pt(r*.62f,a),pt(r*.96f,a)},3);
        // A four-point diffraction star etched into the central dial.
        if(slider.getName()=="character") {
            Path star;
            star.addStar(centre,8,4,17,a*.12f);
            g.setColour(rose.withAlpha(.8f)); g.fillPath(star);
            g.drawLine(centre.x,centre.y-25,centre.x,centre.y+25,1);
        }
    }
};

class Panel final:public Component,private Timer {
    Theme theme;
    Tree& tree;
    Services& service;
    Image background=ImageCache::getFromMemory(HeavyArt::Mist_png,HeavyArt::Mist_pngSize);
    Slider dial[count];
    TextButton match{"MATCH"},dry{"DRY"},delta{"DELTA"},reset{"RESET"},automatic{"AUTO"},learn{"LEARN"},apply{"APPLY"};
    ComboBox factor;
    std::unique_ptr<Tree::SliderAttachment> sliderBinding[count];
    std::unique_ptr<Tree::ButtonAttachment> autoBinding;
    std::unique_ptr<ParameterAttachment> factorBinding, enabledBinding;
    TooltipWindow tooltip{this,550};
    int lastStage=-1;
    bool currentAnalysis() const {
        const auto& c=service.capture;
        if(c.stage!=Capture::done) return false;
        for(int i=1;i<count;++i)
            if(std::abs(tree.getRawParameterValue(specs[i].id)->load()-c.used[i])>.0001f) return false;
        return true;
    }
    void timerCallback() override {
        auto& c=service.capture;
        int stage=c.stage.load();
        if(stage!=lastStage) {
            learn.setButtonText(stage==Capture::recording?"STOP":stage==Capture::analysing?"...":"LEARN");
            learn.setEnabled(stage==Capture::recording || stage==Capture::idle || stage==Capture::failed || stage==Capture::done);
            apply.setEnabled(stage==Capture::done);
            apply.setVisible(stage==Capture::done);
            lastStage=stage;
        }
        apply.setEnabled(currentAnalysis());
        auto l=service.listen.load();
        match.setToggleState(l==Listen::match || l==Listen::dry,dontSendNotification);
        dry.setToggleState(l==Listen::dry,dontSendNotification);
        delta.setToggleState(l==Listen::delta,dontSendNotification);
        repaint();
    }
    void history(Graphics& g) {
        auto& d=service.display;
        auto head=d.head.load();
        Path limit,clip;
        for(int i=0;i<Display::size;++i) {
            auto& h=d.history[(head+i)%Display::size];
            float x=20.f+i*2;
            auto bar=[&](float level,Colour col) {
                float y=std::min(44.f,level*33.f);
                g.setColour(col); g.drawVerticalLine(int(x),267-y,267+y);
                g.drawVerticalLine(int(x+1),267-y,267+y);
            };
            bar(h.input,rose.withAlpha(.43f));
            bar(h.output,paper.withAlpha(.7f));
            auto add=[&](Path& path,float v) {
                float y=225+std::min(84.f,v*6);
                if(i==0) path.startNewSubPath(x,y); else path.lineTo(x,y);
            };
            add(limit,h.reduction); add(clip,h.clip);
        }
        g.setColour(ash.withAlpha(.43f)); g.drawHorizontalLine(267,20,980);
        g.setColour(paper.withAlpha(.77f)); g.strokePath(clip,PathStrokeType(1));
        g.setColour(Colour(0xffe45368)); g.strokePath(limit,PathStrokeType(1.7f));
    }
public:
    Panel(Tree& t,Services& s):tree(t),service(s) {
        setLookAndFeel(&theme);
        setSize(width,height);
        for(int i=0;i<count;++i) {
            if(i==autoRelease || i==oversampling || i==oversamplingEnabled) continue;
            auto& control=dial[i];
            control.setName(specs[i].id);
            addAndMakeVisible(control);
            control.setSliderStyle(i<=ceiling?Slider::RotaryHorizontalVerticalDrag:Slider::LinearHorizontal);
            control.setTextBoxStyle(i<=ceiling?Slider::TextBoxBelow:Slider::TextBoxRight,false,i<=ceiling?160:83,26);
            sliderBinding[i]=std::make_unique<Tree::SliderAttachment>(tree,specs[i].id,control);
            control.setDoubleClickReturnValue(true,specs[i].initial);
            control.setTextValueSuffix(String(" ")+specs[i].unit);
            control.setNumDecimalPlacesToDisplay(i==ceiling?2:i==character || i==link || i==release?0:1);
        }
        for(auto* b:{&match,&dry,&delta,&reset,&automatic,&learn,&apply}) addAndMakeVisible(b);
        match.setBounds(640,25,79,29); dry.setBounds(724,25,64,29);
        delta.setBounds(793,25,78,29); reset.setBounds(895,25,78,29);
        match.setTooltip("Lock current loudness difference and audition the matched master.");
        dry.setTooltip("Compare the latency-aligned original at matched loudness.");
        delta.setTooltip("Monitor the difference from the driven input. Lower monitor volume first.");
        reset.setTooltip("Clear history and loudness readings.");
        learn.setTooltip("Capture 1 to 12 seconds of playback. Press STOP to analyse early.");
        match.onClick=[this]{ auto l=service.listen.load(); service.listen=(l==Listen::match||l==Listen::dry)?Listen::master:Listen::match; };
        dry.onClick=[this]{ service.listen=service.listen==Listen::dry?Listen::match:Listen::dry; };
        delta.onClick=[this]{ service.listen=service.listen==Listen::delta?Listen::master:Listen::delta; };
        reset.onClick=[this]{ service.display.clear=true; };
        learn.onClick=[this] {
            auto& c=service.capture;
            int stage=c.stage.load();
            if(stage==Capture::recording) c.stage.compare_exchange_strong(stage,Capture::finish);
            else if(stage==Capture::idle || stage==Capture::done || stage==Capture::failed) c.stage=Capture::arm;
            timerCallback();
        };
        apply.onClick=[this] {
            auto& c=service.capture;
            if(!currentAnalysis()) return;
            auto* p=tree.getParameter(specs[gain].id);
            p->beginChangeGesture(); p->setValueNotifyingHost(p->convertTo0to1(c.suggested)); p->endChangeGesture();
            c.stage=Capture::idle;
        };
        dial[gain].setBounds(125,363,176,169);
        dial[character].setBounds(412,363,176,169);
        dial[ceiling].setBounds(699,363,176,169);
        dial[release].setBounds(22,578,185,28);
        automatic.setBounds(209,579,59,25);
        automatic.setClickingTogglesState(true);
        autoBinding=std::make_unique<Tree::ButtonAttachment>(tree,specs[autoRelease].id,automatic);
        dial[lookahead].setBounds(298,578,175,28);
        dial[link].setBounds(510,578,192,28);
        addAndMakeVisible(factor); factor.setBounds(793,579,178,25);
        factor.addItemList({"Off","4x","8x","16x"},1);
        factor.setTooltip("Off runs the clipper at host rate. True peak protection stays active.");
        // Combine two host parameters without changing the original 0, 0.5, 1 automation.
        auto* rateParam=tree.getParameter(specs[oversampling].id);
        auto* enabledParam=tree.getParameter(specs[oversamplingEnabled].id);
        auto syncFactor=[this,rateParam,enabledParam](float) {
            // APVTS's raw-value listener may run after this synchronous callback.
            bool enabled=enabledParam->getValue()>.5f;
            int ratio=int(rateParam->convertFrom0to1(rateParam->getValue()));
            factor.setSelectedItemIndex(enabled?ratio+1:0,dontSendNotification);
        };
        factorBinding=std::make_unique<ParameterAttachment>(*rateParam,syncFactor);
        enabledBinding=std::make_unique<ParameterAttachment>(*enabledParam,syncFactor);
        factor.onChange=[this] {
            int index=factor.getSelectedItemIndex();
            if(index>0) factorBinding->setValueAsCompleteGesture(float(index-1));
            enabledBinding->setValueAsCompleteGesture(index>0?1.f:0.f);
        };
        enabledBinding->sendInitialUpdate();
        dial[target].setBounds(94,635,178,28);
        learn.setBounds(293,634,86,29); apply.setBounds(887,634,85,29);
        timerCallback(); startTimerHz(25);
    }
    ~Panel() override { stopTimer(); service.listen=Listen::master; setLookAndFeel(nullptr); }
    void paint(Graphics& g) override {
        g.fillAll(ink);
        g.drawImage(background,Rectangle<float>(0,-74,1000,563),RectanglePlacement::stretchToFit);
        ColourGradient shade(ink.withAlpha(.93f),0,0,ink,0,490,false);
        shade.addColour(.27,ink.withAlpha(.04f));
        shade.addColour(.39,ink.withAlpha(.22f));
        shade.addColour(.51,ink.withAlpha(.55f));
        shade.addColour(.71,ink.withAlpha(.7f));
        g.setGradientFill(shade); g.fillRect(0,0,1000,490);
        g.setColour(ink.withAlpha(.4f)); g.fillRect(0,0,1000,70);
        label(g,"Heavy Maximizer",{26,2,440,60},face(43,true,-.05f).italicised(),paper,Justification::centredLeft);
        label(g,"MELANCHOLY DOLPHIN    /    TRUE PEAK",{29,48,415,18},face(11,false,.19f),ash,Justification::centredLeft);
        auto& d=service.display;
        auto number=[](float v,int digits=1) {return v<=-99?"--":String(v,digits);};
        auto stat=[&](int x,int y,String text,String value,Colour color) {
            g.setColour(ink.withAlpha(.67f)); g.fillRect(x,y,140,51);
            label(g,text,{x+8,y+2,125,18},face(12,false,.11f),ash);
            label(g,value,{x,y+18,140,31},face(26),color);
        };
        stat(26,90,"IN    LUFS-S",number(d.shortIn),paper);
        stat(26,144,"IN    LUFS-I",number(d.integratedIn),paper);
        stat(834,90,"OUT   LUFS-S",number(d.shortOut),paper);
        stat(834,144,"OUT   LUFS-I",number(d.integratedOut),paper);
        auto listen=service.listen.load();
        if(listen!=Listen::master) {
            g.setColour(rose);g.fillRect(362,86,276,24);
            label(g,listen==Listen::dry?"MONITOR  /  MATCHED DRY":listen==Listen::match?"MONITOR  /  MATCHED MASTER":"MONITOR  /  DELTA",{362,86,276,24},face(14,false,.08f),ink);
        }
        history(g);
        label(g,"CLIP",{24,200,48,24},face(13,false,.1f));
        label(g,"LIMIT   "+number(d.currentGR)+" dB",{80,200,164,24},face(13,false,.08f),rose,Justification::centredLeft);
        label(g,"MAX GR  "+number(d.maxGR)+" dB     MAX TP  "+number(d.maxTP,2)+" dBTP",{542,197,432,28},face(16),paper,Justification::centredRight);
        for(int x:{213,500,787}) {
            const bool middle=x==500;
            label(g,middle?"CHARACTER":x==213?"GAIN":"CEILING",{x-110,332,220,26},face(17,false,.21f),middle?rose:paper);
            label(g,middle?"Clean":x==213?"-12":"-12",{x-107,474,61,22},face(14,true).italicised(),ash);
            label(g,middle?"Heavy":x==213?"+30":"0",{x+46,474,61,22},face(14,true).italicised(),ash);
        }
        g.setColour(ash.withAlpha(.25f));
        for(int y:{70,321,542,618}) g.drawHorizontalLine(y,24,976);
        for(int x:{356,644}) g.drawVerticalLine(x,353,514);
        auto small=[&](int x,int y,String str) {
            label(g,str,{x,y,205,21},face(13,false,.16f),ash,Justification::centredLeft);
        };
        small(28,554,"RELEASE"); small(303,554,"LOOKAHEAD"); small(514,554,"STEREO LINK");
        small(793,554,"OVERSAMPLING"); small(28,638,"TARGET");
        auto& c=service.capture;
        String status;
        switch(c.stage.load()) {
            case Capture::arm: status="Waiting for playback..."; break;
            case Capture::recording: status="Listening   /   "+String(c.seconds.load(),1)+" s   /   12 s"; break;
            case Capture::finish: case Capture::ready: case Capture::analysing:
                status="Analysing   /   "+String(c.progress.load()*10)+" %"; break;
            case Capture::failed: status="Insufficient audio or target out of range. Retry."; break;
            case Capture::done:
                if(!currentAnalysis()) { status="Settings changed. Run Learn again."; break; }
                status=String(c.seconds.load(),1)+"s   Gain "+String(c.suggested,1)+" dB   "+String(c.predicted,1)+" LUFS   GR "+String(c.reduction,1)+" dB   "+String(c.efficiency,2)+" LU/dB"; break;
            default: status="Analyse up to 12 seconds of playback."; break;
        }
        label(g,status,{402,633,477,32},face(14),c.stage==Capture::done?rose:ash,Justification::centredLeft);
    }
};

class Editor final:public AudioProcessorEditor {
    Panel panel;
public:
    explicit Editor(Processor& p):AudioProcessorEditor(p),panel(p.tree,p.services) {
        addAndMakeVisible(panel);
        setResizable(true,true);
        setResizeLimits(750,512,1750,1194);
        getConstrainer()->setFixedAspectRatio(double(width)/height);
        setSize(width,height);
    }
    void resized() override { panel.setTransform(AffineTransform::scale(getWidth()/float(width),getHeight()/float(height))); }
};
}
AudioProcessorEditor* Processor::createEditor() { return new Editor(*this); }
}
