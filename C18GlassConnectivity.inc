// Connectivity-only surfaces. This fragment is included in C18GlassHost.m
// after the generic glass helpers and before C18GlassWalk.
static IMP c18ConnectivityPreviewOriginal, c18ConnectivityDismissPreviewOriginal;
static UITargetedPreview *C18GlassConnectivityPreview(id self, SEL cmd,
        UIContextMenuInteraction *interaction, UIContextMenuConfiguration *configuration) {
    IMP orig=cmd==sel_registerName("contextMenuInteraction:previewForDismissingMenuWithConfiguration:")
        ? c18ConnectivityDismissPreviewOriginal : c18ConnectivityPreviewOriginal;
    UITargetedPreview *native=orig ? ((id(*)(id,SEL,id,id))orig)(self,cmd,interaction,configuration) : nil;
    // Only customize a C18Tile's own preview; leave unrelated/system menus and
    // every other delegate's preview path intact.
    UIView *source=interaction.view;
    if (!C18GlassIs(self,"C18Tile") || source!=self || !source.window) return native;
    UIView *owner=source.superview;
    while(owner && !C18GlassIs(owner,"C18ConnectivityView")) owner=owner.superview;
    if (!owner) return native;
    UIPreviewParameters *parameters=[UIPreviewParameters new];
    parameters.backgroundColor=UIColor.clearColor;
    CGFloat radius=source.layer.cornerRadius>0 ? source.layer.cornerRadius : MIN(CGRectGetWidth(source.bounds),CGRectGetHeight(source.bounds))*.22;
    parameters.visiblePath=[UIBezierPath bezierPathWithRoundedRect:source.bounds cornerRadius:radius];
    return native.target ? [[UITargetedPreview alloc] initWithView:source parameters:parameters target:native.target] : [[UITargetedPreview alloc] initWithView:source parameters:parameters];
}
static void C18GlassInstallConnectivity(void) {
    static BOOL installed[2];
    Class cls=objc_getClass("C18Tile");
    const char *names[]={"contextMenuInteraction:previewForHighlightingMenuWithConfiguration:",
                        "contextMenuInteraction:previewForDismissingMenuWithConfiguration:"};
    IMP *orig[]={&c18ConnectivityPreviewOriginal,&c18ConnectivityDismissPreviewOriginal};
    for (NSUInteger i=0;i<2;i++) {
        SEL selector=sel_registerName(names[i]);
        if (installed[i] || !C18HookCanInstall(cls,selector,"@",@[@"@",@"@"])) continue;
        installed[i]=YES;
        MSHookMessageEx(cls,selector,(IMP)C18GlassConnectivityPreview,orig[i]);
    }
}
static BOOL C18GlassVisitConnectivity(UIView *view, UIView *scope, NSMutableSet<UIView *> *seen) {
    if (!view || !scope || !seen || !C18GlassIs(view,"C18ConnectivityView") ||
        !C18GlassVisibleInModule(view,scope)) return NO;
    C18GlassInstallConnectivity();

    BOOL visited=NO;
    NSMutableArray<UIView *> *todo=[NSMutableArray arrayWithObject:view];
    NSUInteger budget=1024;
    while (todo.count && budget--) {
        UIView *node=todo.lastObject;
        [todo removeLastObject];
        if (!C18GlassVisibleInModule(node,scope) || [node isKindOfClass:C18GlassView.class]) continue;

        BOOL round=C18GlassIs(node,"C18RoundButton");
        BOOL tile=C18GlassIs(node,"C18Tile");
        if (round || tile) {
            const char *ivar=round ? "_normalBackground" : "_material";
            UIView *surface=C18GlassIvar(node,ivar);
            if ([surface isKindOfClass:UIView.class] && surface!=node &&
                [surface isDescendantOfView:node] && C18GlassFiniteRect(surface.bounds)) {
                BOOL eligible=NO;
                if (C18GlassIsMaterial(surface)) eligible=C18GlassDedicatedMaterial(surface);
                else if (round && [surface class]==UIView.class && (surface.subviews.count==0 || (surface.subviews.count==1 && [surface.subviews.firstObject isKindOfClass:C18GlassView.class])) &&
                         !surface.gestureRecognizers.count && !surface.isAccessibilityElement &&
                         !surface.interactions.count) eligible=YES;
                if (eligible) {
                    // Sibling at the normal plate's existing z-order, below the selected
                    // plate / glyph. Mask normal paint, not the button or its clips.
                    CGFloat r=round ? MIN(surface.bounds.size.width,surface.bounds.size.height)*0.5 : surface.layer.cornerRadius;
                    C18GlassBind(surface,scope,YES,NO,r,seen);
                    visited=YES;
                }
            }
        }
        // Descend through native connectivity owners only. Stop at C18Tile and
        // C18RoundButton: their internals are not independent glass owners.
        if (node!=view && (round || tile)) continue;
        for (UIView *child in [node.subviews copy]) [todo addObject:child];
    }
    return visited;
}
