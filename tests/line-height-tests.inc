void CheckNoteLineGeometry() {
    const auto base=NativeNoteLayoutRect();
    D2RL::Widgets::Rect root{},child{};
    Check(FittedNoteRects({2.0F/3.0F,31},root,child) && child.height==48,
        "observed native 31-pixel line was not admitted by the 30-pixel field regression");
    bool coversEveryScale=true,centersPreserved=true;
    // Include common displays and intermediate UI scales with fractional pixels.
    // Model integer line metrics conservatively; the runtime gets real native metrics.
    for (int pixels=600;pixels<=4320;pixels+=15) {
        const float scale=static_cast<float>(pixels)/2160.0F;
        const int line=static_cast<int>(std::ceil(46.5*scale));
        if (!FittedNoteRects({scale,line},root,child)
                || static_cast<int>(child.height*scale)<line+1 || child.height<base.height
                || child.width!=base.width || root.height!=child.height || child.x || child.y) coversEveryScale=false;
        if (root.x!=base.x || root.y*2+root.height!=base.y*2+base.height) centersPreserved=false;
    }
    Check(coversEveryScale,"minimum input height failed at another resolution or fractional scale");
    Check(centersPreserved,"automatic line-height fitting moved the field center");
    const int storedHeight=Placement.height;
    Check(FittedNoteRects({1,20},root,child) && child.height==base.height && Placement.height==storedHeight,
        "already tall field was shrunk or stored geometry was rewritten");
    Check(!FittedNoteRects({0,31},root,child) && !FittedNoteRects({0.666F,0},root,child)
        && !FittedNoteRects({0.01F,4096},root,child),"invalid or unbounded font metrics were accepted");
}
