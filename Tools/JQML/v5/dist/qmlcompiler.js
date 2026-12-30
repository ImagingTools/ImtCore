(()=>{var n={143(n){let e={aliceblue:"#f0f8ff",grey:"#808080",darkgrey:"#a9a9a9",dimgrey:"#696969",slategrey:"#708090",lightslategrey:"#778899",darkslategrey:"#2f4f4f",antiquewhite:"#faebd7",aqua:"#00ffff",aquamarine:"#7fffd4",azure:"#f0ffff",beige:"#f5f5dc",bisque:"#ffe4c4",black:"#000000",blanchedalmond:"#ffebcd",blue:"#0000ff",blueviolet:"#8a2be2",brown:"#a52a2a",burlywood:"#deb887",cadetblue:"#5f9ea0",chartreuse:"#7fff00",chocolate:"#d2691e",coral:"#ff7f50",cornflowerblue:"#6495ed",cornsilk:"#fff8dc",crimson:"#dc143c",cyan:"#00ffff",darkblue:"#00008b",darkcyan:"#008b8b",darkgoldenrod:"#b8860b",darkgray:"#a9a9a9",darkgreen:"#006400",darkkhaki:"#bdb76b",darkmagenta:"#8b008b",darkolivegreen:"#556b2f",darkorange:"#ff8c00",darkorchid:"#9932cc",darkred:"#8b0000",darksalmon:"#e9967a",darkseagreen:"#8fbc8f",darkslateblue:"#483d8b",darkslategray:"#2f4f4f",darkturquoise:"#00ced1",darkviolet:"#9400d3",deeppink:"#ff1493",deepskyblue:"#00bfff",dimgray:"#696969",dodgerblue:"#1e90ff",firebrick:"#b22222",floralwhite:"#fffaf0",forestgreen:"#228b22",fuchsia:"#ff00ff",gainsboro:"#dcdcdc",ghostwhite:"#f8f8ff",gold:"#ffd700",goldenrod:"#daa520",gray:"#808080",green:"#008000",greenyellow:"#adff2f",honeydew:"#f0fff0",hotpink:"#ff69b4",indianred:"#cd5c5c",indigo:"#4b0082",ivory:"#fffff0",khaki:"#f0e68c",lavender:"#e6e6fa",lavenderblush:"#fff0f5",lawngreen:"#7cfc00",lemonchiffon:"#fffacd",lightblue:"#add8e6",lightcoral:"#f08080",lightcyan:"#e0ffff",lightgoldenrodyellow:"#fafad2",lightgrey:"#d3d3d3",lightgray:"#d3d3d3",lightgreen:"#90ee90",lightpink:"#ffb6c1",lightsalmon:"#ffa07a",lightseagreen:"#20b2aa",lightskyblue:"#87cefa",lightslategray:"#778899",lightsteelblue:"#b0c4de",lightyellow:"#ffffe0",lime:"#00ff00",limegreen:"#32cd32",linen:"#faf0e6",magenta:"#ff00ff",maroon:"#800000",mediumaquamarine:"#66cdaa",mediumblue:"#0000cd",mediumorchid:"#ba55d3",mediumpurple:"#9370db",mediumseagreen:"#3cb371",mediumslateblue:"#7b68ee",mediumspringgreen:"#00fa9a",mediumturquoise:"#48d1cc",mediumvioletred:"#c71585",midnightblue:"#191970",mintcream:"#f5fffa",mistyrose:"#ffe4e1",moccasin:"#ffe4b5",navajowhite:"#ffdead",navy:"#000080",oldlace:"#fdf5e6",olive:"#808000",olivedrab:"#6b8e23",orange:"#ffa500",orangered:"#ff4500",orchid:"#da70d6",palegoldenrod:"#eee8aa",palegreen:"#98fb98",paleturquoise:"#afeeee",palevioletred:"#db7093",papayawhip:"#ffefd5",peachpuff:"#ffdab9",peru:"#cd853f",pink:"#ffc0cb",plum:"#dda0dd",powderblue:"#b0e0e6",purple:"#800080",rebeccapurple:"#663399",red:"#ff0000",rosybrown:"#bc8f8f",royalblue:"#4169e1",saddlebrown:"#8b4513",salmon:"#fa8072",sandybrown:"#f4a460",seagreen:"#2e8b57",seashell:"#fff5ee",sienna:"#a0522d",silver:"#c0c0c0",skyblue:"#87ceeb",slateblue:"#6a5acd",slategray:"#708090",snow:"#fffafa",springgreen:"#00ff7f",steelblue:"#4682b4",tan:"#d2b48c",teal:"#008080",thistle:"#d8bfd8",tomato:"#ff6347",turquoise:"#40e0d0",violet:"#ee82ee",wheat:"#f5deb3",white:"#ffffff",whitesmoke:"#f5f5f5",yellow:"#ffff00",yellowgreen:"#9acd32"};function t(n){if(n===void 0)throw"Cannot assign [undefined] to color";if(n===null||"number"==typeof n||"boolean"==typeof n)return"#000000";if("string"!=typeof n)throw"Cannot assign QJSValue to color";if(n==="")return"#000000";let t=n.toLowerCase();if(t==="transparent")return"#00000000";if(e[t])return e[t];if(t[0]==="#"){if(t.length===4)return"#"+t[1]+t[1]+t[2]+t[2]+t[3]+t[3];if(t.length===5)return"#"+t[1]+t[1]+t[2]+t[2]+t[3]+t[3]+t[4]+t[4];if(t.length===7||t.length===9)return t}return"#000000"}let r=Math.fround,o=n=>n>=0?Math.trunc(r(n+.5)):Math.trunc(r(n-.5)),i=(n,e,t)=>r(r(n*e)+t),s=(n,e)=>o(r(n*e)),l=n=>n-(n+128>>8)+128>>8;function u(n,e,t){let r=parseInt(n.substr(e,t),16);return Number.isNaN(r)?-1:r}function f(n){if("string"!=typeof n)return null;let t=n.trim().toLowerCase();if(t==="transparent")return{a:0,r:0,g:0,b:0};if(e[t])t=e[t];if(t[0]!=="#"||!/^#[0-9a-f]+$/.test(t))return null;let r=t.length-1,o=n=>n*257;if(r===3)return{a:65535,r:o(u(t,1,1)*17),g:o(u(t,2,1)*17),b:o(u(t,3,1)*17)};if(r===6)return{a:65535,r:o(u(t,1,2)),g:o(u(t,3,2)),b:o(u(t,5,2))};if(r===8)return{a:o(u(t,1,2)),r:o(u(t,3,2)),g:o(u(t,5,2)),b:o(u(t,7,2))};if(r===9){let n=n=>n<<4|n>>8;return{a:65535,r:n(u(t,1,3)),g:n(u(t,4,3)),b:n(u(t,7,3))}}return r===12?{a:65535,r:u(t,1,4),g:u(t,5,4),b:u(t,9,4)}:null}function c(n){let e=n=>l(n).toString(16).padStart(2,"0");return(l(n.a)==255?"#":"#"+e(n.a))+e(n.r)+e(n.g)+e(n.b)}function p(n){let e=n.r,t=n.g,o=n.b,v=Math.max(e,t,o),i=Math.min(e,t,o),a={a:n.a,h:65535,s:0,v};if(v===i)return a;let l=r(v-i);a.s=s(r(l/v),65535);let u;if(v===e){if((u=r(r(t-o)/l))<0)u=r(u+6)}else u=v===t?r(2+r(r(o-e)/l)):r(4+r(r(e-t)/l));return a.h=s(u,6e3),a}function d(n){let e={a:n.a,r:n.v,g:n.v,b:n.v};if(n.s===0||n.h===65535)return e;let t=n.h===36e3?0:r(n.h/6e3),o=r(n.s/65535),a=r(n.v/65535),l=Math.trunc(t),u=r(t-l),f=r(a*r(1-o)),c=n=>s(n,65535);if(l&1){let n=r(a*i(-o,u,1));l===1?Object.assign(e,{r:c(n),g:c(a),b:c(f)}):Object.assign(e,l===3?{r:c(f),g:c(n),b:c(a)}:{r:c(a),g:c(f),b:c(n)})}else{let n=r(a*i(-o,r(1-u),1));l===0?Object.assign(e,{r:c(a),g:c(n),b:c(f)}):Object.assign(e,l===2?{r:c(f),g:c(a),b:c(n)}:{r:c(n),g:c(f),b:c(a)})}return e}let m=n=>Math.max(0,Math.min(1,n));function _(n,e,t,o=1){let i=n=>s(r(m(Number(n))),65535);return c({a:i(o),r:i(n),g:i(e),b:i(t)})}function h(n,e,t,o=1){if((n=Number(n))!==-1)n=m(n);let h=n===-1?65535:s(r(n),36e3);if(h===36e3)h=0;let a=n=>s(r(m(Number(n))),65535);return c(function(n){let e={a:n.a,r:n.l,g:n.l,b:n.l};if(n.s===0||n.h===65535)return e;if(n.l===0)return Object.assign(e,{r:0,g:0,b:0});let t=n.h===36e3?0:r(n.h/36e3),o=r(n.s/65535),a=r(n.l/65535),l=a<.5?r(a*r(1+o)):i(-a,o,r(a+o)),u=i(2,a,-l),f=r(1/3),c=[r(t+f),t,r(t-f)],p=[];for(let n=0;n<3;n++){let e=c[n];if(e<0)e=r(e+1);else if(e>1)e=r(e-1);let t=r(e*6),o;o=t<1?i(r(l-u),t,u):r(e*2)<1?l:r(e*3)<2?i(r(r(l-u)*r(r(r(2)/3)-e)),6,u):u;let a=s(o,65535);p.push(a===1?0:a)}return Object.assign(e,{r:p[0],g:p[1],b:p[2]})}({a:a(o),h,s:a(e),l:a(t)}))}function S(n,e,t,o=1){if((n=Number(n))!==-1)n=m(n);let i=n=>s(r(m(Number(n))),65535);return c(d({a:i(o),h:n===-1?65535:s(r(n),36e3),s:i(e),v:i(t)}))}function v(n,e){if(e<=0)return n;if(e<100)return y(n,Math.trunc(1e4/e));let t=p(n),s=t.s,v=Math.floor(e*t.v/100)>>>0;if(v>65535){if((s-=v-65535)<0)s=0;v=65535}return d(Object.assign(t,{s,v}))}function y(n,e){if(e<=0)return n;if(e<100)return v(n,Math.trunc(1e4/e));let t=p(n);return t.v=Math.floor(t.v*100/e),d(t)}function b(n){return"string"==typeof n?f(n):null}let A=n=>Math.trunc(o(Number(n)*100));function T(n){let e=r(n.r/65535),t=r(n.g/65535),o=r(n.b/65535),i=Math.max(e,t,o),a=Math.min(e,t,o),l=r(i+a),u=r(l*.5),f={a:n.a,h:65535,s:0,l:s(u,65535)};if(i===a)return f;let c=r(i-a),p=u<.5?r(c/l):r(c/r(2-l)),d;d=i===e?r(r(t-o)/c):r(i===t?2+r(r(o-e)/c):4+r(r(e-t)/c));if((d=r(d*60))<0)d=r(d+360);return f.h=s(d,100),f.s=s(p,65535),f}let g=/^#(?:[0-9a-fA-F]{6}|[0-9a-fA-F]{8})$/,w=n=>n===65535?-1:r(n/36e3),E={r:n=>r(n.r/65535),g:n=>r(n.g/65535),b:n=>r(n.b/65535),a:n=>r(n.a/65535),hsvHue:n=>w(p(n).h),hsvSaturation:n=>r(p(n).s/65535),hsvValue:n=>r(p(n).v/65535),hslHue:n=>w(T(n).h),hslSaturation:n=>r(T(n).s/65535),hslLightness:n=>r(T(n).l/65535),valid:()=>!0};n.exports={NAMED:e}},904(n){let e=["WorkerScript","QtObject","Component","Timer","Connections","Binding"],t=["SortFilterProxyModel","ValueFilter","FunctionFilter","RoleSorter","StringSorter","FunctionSorter"],r=["ListModel","ListElement","Instantiator","ItemSelectionModel","DelegateChooser","DelegateChoice","DelegateModel","DelegateModelGroup","Package","ObjectModel",...t],o=["TableModel","TableModelColumn","TreeModel","DelegateChooser","DelegateChoice"],i=["Shape","ShapePath","ShapeGradient","LinearGradient","RadialGradient","ConicalGradient"],s=["PlaceholderText","ColorImage","IconImage","IconLabel","PaddedRectangle","Color"],a=["HorizontalHeaderView","VerticalHeaderView","TableViewDelegate","TreeViewDelegate","SelectionRectangle"],l=["Control","Label","AbstractButton","Button","ToolButton","RoundButton","CheckBox","RadioButton","Switch","DelayButton","TabButton","ItemDelegate","CheckDelegate","RadioDelegate","SwitchDelegate","ScrollBar","ScrollIndicator","Slider","RangeSlider","ProgressBar","BusyIndicator","Dial","PageIndicator","SpinBox","Pane","Frame","GroupBox","Page","ToolBar","ToolSeparator","MenuSeparator","Container","TabBar","SwipeView","TextField","TextArea","Popup","Overlay","ComboBox","ToolTip","DialogButtonBox","Dialog","Menu","MenuItem","Drawer","Action","ActionGroup","ButtonGroup","ScrollView","StackView","SplitView","ApplicationWindow","MenuBar","MenuBarItem","Tumbler","SwipeDelegate","DoubleSpinBox","ContextMenu","SearchField"],u=["CalendarModel","Calendar"],f=[...a,"HorizontalHeaderViewDelegate","VerticalHeaderViewDelegate","SplitHandle",...l,"MonthGrid","DayOfWeekRow","WeekNumberColumn",...u],c=["HeaderViewDelegate",...a,"SplitHandle",...l,"AbstractMonthGrid","AbstractDayOfWeekRow","AbstractWeekNumberColumn",...u],p={QtQml:{types:e,uncreatable:[],transitive:["QtQml.Models"]},"QtQml.WorkerScript":{types:["WorkerScript"],uncreatable:[]},"QtQml.Models":{types:r,uncreatable:[]},QtQuick:{types:[...e,...r,"Item","FocusScope","Rectangle","Gradient","GradientStop","Text","TextInput","TextEdit","TextSelection","Image","AnimatedImage","BorderImage","Canvas","MouseArea","DropArea","Flickable","Column","Row","Flow","Grid","Repeater","Loader","ListView","GridView","TableView","TreeView","Shortcut","IntValidator","DoubleValidator","RegularExpressionValidator","FontLoader","State","PropertyChanges","AnchorChanges","ParentChange","StateChangeScript","Transition","StateGroup","AnchorAnimation","ParentAnimation","PauseAnimation","PropertyAnimation","NumberAnimation","ColorAnimation","RotationAnimation","SmoothedAnimation","SpringAnimation","XAnimator","YAnimator","ScaleAnimator","RotationAnimator","OpacityAnimator","PropertyAction","ScriptAction","SequentialAnimation","ParallelAnimation","Behavior","Window","Translate","Scale","Rotation","Matrix4x4","Accessible","ShaderEffectSource","ShaderEffect","Screen","EnterKey","PinchHandler","PinchArea","Pinch","MultiPointTouchArea","TouchPoint","TapHandler","PointHandler","HoverHandler","DragHandler","WheelHandler","PointerDevice","PointerHandler","Path","PathLine","PathMove","PathQuad","PathCubic","PathArc","PathAngleArc","PathRectangle","PathSvg","PathPolyline","PathMultiline","PathAttribute","PathPercent","PathElement","PathView"],uncreatable:["TextDocument","Keys","KeyNavigation","Animation","Easing","StandardKey","Accessible","Screen","EnterKey","PointerDevice","PointerHandler","PathElement"],transitive:["QtQml"]},"QtQuick.Window":{types:["Window","Screen"],uncreatable:[],transitive:["QtQuick"]},"QtQuick.Layouts":{types:["RowLayout","ColumnLayout","GridLayout","StackLayout","LayoutItemProxy","FlexboxLayout"],uncreatable:["Layout"]},"Qt.labs.qmlmodels":{types:o,uncreatable:[]},"QtQuick.Controls":{types:[],uncreatable:[],transitive:["QtQuick.Controls.Basic"]},"QtQuick.Controls.Basic":{types:f,uncreatable:["Overlay","Calendar","ContextMenu","SplitHandle"]},"QtQuick.Templates":{types:c,uncreatable:["Overlay","Calendar","ContextMenu","SplitHandle"],prefix:"T."},"QtQuick.Effects":{types:["MultiEffect"],uncreatable:[]},"QtQuick.Shapes":{types:i,uncreatable:["ShapeGradient"]},QtPositioning:{types:["Coordinate"],uncreatable:["Coordinate"]},QtLocation:{types:["Map","Plugin","PluginParameter","MapQuickItem","MapCircle","MapRectangle","MapPolyline","MapPolygon","MapItemView"],uncreatable:["MapObject"],transitive:["QtPositioning"]},"QtQuick.Controls.impl":{types:s,uncreatable:["Color"]},"QtQuick.Dialogs":{types:["FileDialog","FolderDialog","ColorDialog"],uncreatable:[]},QtWebSockets:{types:["WebSocket"],uncreatable:[]},"Qt5Compat.GraphicalEffects":{types:["DropShadow"],uncreatable:[]},QtCore:{types:["Settings","StandardPaths"],uncreatable:["StandardPaths"]},"Qt.labs.settings":{types:["Settings"],uncreatable:[]},QtTest:{types:["TestCase","SignalSpy"],uncreatable:[]}},d=new Set(["ItemSelectionModel","ObjectModel",...t,"MultiEffect","TableView","TreeView",...o,...f,...c,...s,...i,"Map","Plugin","PluginParameter","MapQuickItem","MapCircle","MapRectangle","MapPolyline","MapPolygon","MapItemView","Coordinate"]);function m(n){let e=p[n];if(!e)return null;if(!e.typeSet)e.typeSet=new Set(e.types);if(!e.uncreatableSet)e.uncreatableSet=new Set(e.uncreatable);let t=e.prefix||"";return{types:e.typeSet,uncreatable:e.uncreatableSet,transitive:e.transitive||[],key:n=>t+n}}function _(n,e=new Set){let t=[];for(let r of p[n]&&p[n].transitive||[])if(!e.has(r))e.add(r),t.push(r,..._(r,e));return t}n.exports={qtModule:m,transitiveModules:_,IMPORTED_TYPES:d}},874(n,e,t){let{NAMED:r}=t(143),o=new Set(["undefined","eval","parseInt","parseFloat","isNaN","isFinite","decodeURI","decodeURIComponent","encodeURI","encodeURIComponent","escape","unescape"]),i={int:"int",real:"real",double:"real",bool:"bool",string:"string",url:"url",color:"color",var:"var",variant:"var"},s={int:"int",real:"double",bool:"bool",string:"QString",url:"QUrl",color:"QColor"};function a(n){let e=n&&n[0]==="stat"?n[1]:n;return!e?null:e[0]==="string"?{type:"string",value:e[1]}:e[0]==="num"?{type:"number",value:e[1]}:e[0]==="name"&&(e[1]==="true"||e[1]==="false")?{type:"boolean",value:e[1]==="true"}:e[0]==="unary-prefix"&&e[1]==="-"&&e[2]&&e[2][0]==="num"?{type:"number",value:-e[2][1]}:null}function l(n,e){switch(n){case"int":return e.type==="number"&&Number.isInteger(e.value)?null:"Invalid property assignment: int expected";case"real":return e.type==="number"?null:"Invalid property assignment: number expected";case"bool":return e.type==="boolean"?null:"Invalid property assignment: boolean expected";case"string":return e.type==="string"?null:"Invalid property assignment: string expected";case"url":return e.type==="string"?null:"Invalid property assignment: url expected";case"color":return e.type==="string"&&function(n){let e=String(n).trim();if(/^#([0-9a-f]{3}|[0-9a-f]{6}|[0-9a-f]{8}|[0-9a-f]{9}|[0-9a-f]{12})$/i.test(e))return!0;let t=e.toLowerCase();return t==="transparent"||Object.prototype.hasOwnProperty.call(r,t)}(e.value)?null:"Invalid property assignment: color expected";default:return null}}function u(n,e,t){let r=n.member(e,t);if(!r)return null;if(r.kind==="alias")return{kind:"alias",readonly:!1};if(r.kind!=="prop")return null;if(r.builtin){if(r.group)return{kind:"group",readonly:!1};let n=!!r.prop.readonly;for(let r of function(n){let e=[];for(let t=n;t;t=t.kind==="qml"?t.file.root.typeRef:null)if(t.kind==="builtin")e.push(t.Class);return e}(e.typeRef))if(r.$readonlyNames&&r.$readonlyNames.has(t))n=!0;return{kind:r.prop.kind==="component"?"object":r.prop.kind,readonly:n}}let o=r.own.propdefs.find(n=>n.name===t);return{kind:i[o.type]||(o.type==="Component"||/^[A-Z]/.test(o.type)||/^list</.test(o.type)?"object":"var"),readonly:o.readonly&&r.own!==e,qmlType:o.type}}function f(n){let e=[];for(let t=n;t;t=t.kind==="qml"?t.file.root.typeRef:null){if(t.kind==="qml")for(let n of t.file.root.propdefs)if(n.required&&!n.value&&!n.elementNode)e.push(n.name);if(t.kind==="builtin"&&t.Class.$qmlRequired)e.push(...t.Class.$qmlRequired)}return e}n.exports={checkFile:function(n,e,t){let r=(t,r,o,i,s)=>n.report(e,t,r,o,i,s);for(let n of e.elements)for(let e of n.inlineComponents||[])if(t)r(0,e.at,"Type "+e.name+" unavailable","inline component "+e.name+" is not supported in Qt.createQmlObject",{line:-1,col:-1,message:"No such file or directory"});let c=new Set;for(let n of e.elements)for(let t of n.inlineComponents||[]){if(e.inlineOf)r(1,t.at,"Nested inline components are not supported");else if(c.has(t.name))r(1,t.at,"Inline component names must be unique per file");c.add(t.name)}for(let n of e.elements){if(n.id){let e=n.idValueAt||n.idAt;if(/^[A-Z]/.test(n.id))r(1,e,"IDs cannot start with an uppercase letter");else if(!/^[a-z_]/.test(n.id))r(1,e,"IDs must start with a letter or underscore");else if(!/^[A-Za-z0-9_]+$/.test(n.id))r(1,e,"IDs must contain only letters, numbers, and underscores");else if(o.has(n.id))r(1,e,"ID illegally masks global JavaScript property")}let t=new Set,i=new Set,s=new Set,a=new Set,l=0;for(let e of n.propdefs){if(t.has(e.name))r(1,e.nameAt,"Duplicate property name");else if(i.has(e.name))r(1,e.nameAt,"Property duplicates alias name");else if(/^[A-Z]/.test(e.name))r(1,e.nameAt,"Property names cannot begin with an upper case letter");if(e.defaultProp&&++l>1)r(1,e.declAt,"Duplicate default property");t.add(e.name)}for(let e of n.aliases){let n=e.nameAt||e.refAt;if(i.has(e.name))r(1,n,"Duplicate alias name");else if(t.has(e.name))r(1,n,"Alias has same name as existing property");else if(/^[A-Z]/.test(e.name))r(1,n,"Alias names cannot begin with an upper case letter");i.add(e.name)}for(let e of n.signals){if(s.has(e.name))r(1,e.nameAt,"Duplicate signal name");else if(/^[A-Z]/.test(e.name))r(1,e.nameAt,"Signal names cannot begin with an upper case letter");s.add(e.name)}for(let t of n.methods){if(a.has(t.name))r(1,t.nameAt,"Duplicate method name");else if(/^[A-Z]/.test(t.name)&&!e.ofTypes)r(1,t.nameAt,"Method names cannot begin with an upper case letter");a.add(t.name)}let u=new Set(n.propdefs.filter(n=>n.value||n.elementNode).map(n=>n.name));for(let e of n.assigns){if(u.has(e.name))r(1,e.nameAt||e,"Property value set multiple times");u.add(e.name)}}for(let n of e.scopes)if(n.duplicateId)r(2,n.duplicateId.idAt,"id is not unique");for(let t of e.elements){for(let n of t.aliases)if(!t.scope.ids.has(n.path[0]))r(2,n.refAt,'Invalid alias reference. Unable to find id "'+n.path[0]+'"');for(let n of t.propdefs){let e=i[n.type],t=n.value?a(n.value):null;if(e&&t){let o=l(e,t);if(o)r(2,n.valueAt||n.nameAt,o)}if(e&&e!=="var"&&n.element)r(2,n.nameAt,'Cannot assign value of type "'+n.element.type+'" to property "'+n.name+'", expecting "'+(s[e]||n.type)+'"')}for(let e of t.assigns){if(e.name.indexOf(".")>=0)continue;let o=u(n,t,e.name);if(!o)continue;let i=e.value?a(e.value):null;if(o.readonly){r(2,!i&&!e.element&&o.kind==="int"?e.nameAt:e.valueAt||e.nameAt,'Invalid property assignment: "'+e.name+'" is a read-only property');continue}if(i){let n=l(o.kind,i);if(n)r(2,e.valueAt||e.nameAt,n)}if(e.element&&s[o.kind])r(2,e.nameAt,'Cannot assign value of type "'+e.element.type+'" to property "'+e.name+'", expecting "'+s[o.kind]+'"')}}if(t){for(let n of e.root.propdefs)if(n.required&&!n.value&&!n.elementNode)r(3,n.declAt,"Required property "+n.name+" was not initialized");for(let n of e.elements)if(!(n===e.root||n.scope.isDelegate))for(let e of f(n.typeRef))if(!(n.assigns.some(n=>n.name===e)||n.propdefs.some(n=>n.name===e&&(n.value||n.elementNode))))r(3,{line:n.line,col:n.col},"Required property "+e+" was not initialized")}}}},70(n,e,t){let r=t(482),o=t(820),i=t(484),{rewriteValue:s,rewriteHandler:a,rewriteMethod:l,methodWaits:u,expressionText:f}=t(908),{emitScript:c,loadScript:p,isPure:d}=t(799),{checkFile:m}=t(874),{inlineModel:_}=t(302),{selectVersion:h}=t(779),{qtModule:S,transitiveModules:v,IMPORTED_TYPES:y}=t(904),b=new Set(["Math","JSON","Date","Number","String","Boolean","Array","Object","RegExp","Error","TypeError","RangeError","Promise","Map","Set","WeakMap","WeakSet","Symbol","Infinity","NaN","undefined","isNaN","isFinite","parseInt","parseFloat","encodeURIComponent","decodeURIComponent","encodeURI","decodeURI","escape","unescape","console","setTimeout","clearTimeout","setInterval","clearInterval","arguments","eval","window","document","navigator","location","localStorage","XMLHttpRequest","FileReader","Blob","URL","performance","qsTr","qsTranslate","qsTrId","QT_TR_NOOP","QT_TRID_NOOP","QT_TRANSLATE_NOOP","Uint8Array","Int32Array","Float32Array","Float64Array","ArrayBuffer","DataView","globalThis","BigInt","Intl","Reflect","Proxy","alert","print","gc"]),A=new Map([["com.imtcore.imtqml",new Set(["NetworkEventInterceptor","DocumentServiceController","DataModelController"])]]),T={int:"int",real:"real",double:"real",bool:"bool",string:"string",url:"string",point:"point",size:"size",rect:"rect",color:"color",var:"var",variant:"var",Component:"component"},g=/^[A-Za-z_$][\w$]*$/,w=/\u0001(\d+)\u0001/g,E=/\bT\d*_\w*\$(?!\(\))/,k=new Set(["states","transitions","targets","animations","changes","transform","filters","sorters","groups","touchPoints"]),x=new Set(["data","children","resources"]),D=new Set(["color","point","size","rect","font","vector2d","vector3d","vector4d","quaternion","matrix4x4"]);function N(n){return n&&n.path.length>=2&&["data","children"].includes(n.path[n.path.length-1])}class O{constructor(n,e,t,r,o){this.name=n,this.kind=e,this.Class=t,this.file=r,this.ref=o,this.base=null}}function R(n){let e=[];for(let t of n.split("/"))if(t==="..")e.pop();else if(t&&t!==".")e.push(t);return e.join("/")}function I(n){if(!n)return!1;switch(n[0]){case"stat":return I(n[1]);case"num":case"string":case"regexp":case"atom":return!0;case"name":return n[1]==="true"||n[1]==="false"||n[1]==="null"||n[1]==="undefined";case"array":return n[1].every(I);case"object":return n[1].every(n=>n.length<3&&I(n[1]));case"unary-prefix":case"unary-postfix":return I(n[2]);case"binary":return I(n[2])&&I(n[3]);case"conditional":return I(n[1])&&I(n[2])&&I(n[3]);default:return!1}}function C(n){for(let e of[...n.values()])for(let t of e.elements)for(let r of t.inlineComponents||[]){if(!e.inlineTypes)e.inlineTypes=new Map;if(e.inlineTypes.has(r.name))continue;let t=_(e,r);t.inlineTypes=e.inlineTypes,e.inlineTypes.set(r.name,t),n.set(e.url+"#"+r.name,t)}}class F{constructor(n,e){this.files=n,this.fnCodes=[],this.entry=e,this.types=new Map,this.modules=n.$modules||new Map,this.byDir=new Map,this.byName=new Map,this.warnings=[],this.out=[],this.functionCount=0;if(!n.$document)C(n);for(let n of Object.keys(r.types))this.types.set(n,new O(n,"builtin",r.types[n],null,g.test(n)?"JQ.types."+n:"JQ.types["+JSON.stringify(n)+"]"));this.scripts=new Map,this.scriptUrls=new Map,this.moduleScripts=new Map;for(let[e,t]of n.$scripts||[])this.moduleScripts.set(e,this.scriptRef(t));for(let e of n.values()){e.scriptImports=new Map;if("function"==typeof i.resolve){for(let n of e.imports){let t=String(n.path||"").replace(/^["']|["']$/g,"");if(!t.endsWith(".js"))continue;let r=t.startsWith("qrc:"),s=r?this.files.$qrcFile&&this.files.$qrcFile(t,e.fileName):i.resolve(i.dirname(e.fileName),t);if(!s||!o.existsSync(s))this.warn(e,n.line||0,"script "+t+" is not found"),s||(s=i.resolve(i.dirname(e.fileName),t.replace(/^[a-z]+:\/*/i,"")));let a=r?t:(e.url||"").slice(0,(e.url||"").lastIndexOf("/")+1)+t;if(!this.scriptUrls.has(i.normalize(s)))this.scriptUrls.set(i.normalize(s),R(a));if(n.as)e.scriptImports.set(n.as,this.scriptRef(s))}for(let n of e.documentImports||[]){if(!n.endsWith(".js")||/^[a-z]+:/i.test(n))continue;let t=i.resolve(i.dirname(e.fileName),n);if(!o.existsSync(t))continue;let r=(e.url||"").slice(0,(e.url||"").lastIndexOf("/")+1)+n;if(!this.scriptUrls.has(i.normalize(t)))this.scriptUrls.set(i.normalize(t),R(r));this.scriptRef(t)}}}let t=new Set;for(let r of e?[e,...n.values()]:n.values()){if(r.typeRef)continue;let n="T_"+(r.inlineOf?r.inlineOf.name+"$":"")+r.name;for(let e=2;t.has(n);e++)n="T"+e+"_"+r.name;t.add(n),r.typeRef=new O(r.name,"qml",null,r,n);if(!r.inlineOf){if(!this.byDir.has(r.dir))this.byDir.set(r.dir,new Map);this.byDir.get(r.dir).set(r.name,r);if(!this.byName.has(r.name))this.byName.set(r.name,[]);this.byName.get(r.name).push(r)}}for(let e of n.values())this.resolveImports(e)}resolveImports(n){n.typeImports=[],n.namespaces=new Map,n.nativeNames=new Set;for(let e of n.imports){let t=String(e.path||"").replace(/^["']|["']$/g,"");if(t.endsWith(".js"))continue;if(e.isModule&&!e.as&&A.has(t))for(let e of A.get(t))n.nativeNames.add(e);let r=e.isModule?this.modules.has(t)?{module:t,version:e.version}:S(t)?{qt:t}:null:e.dirKey?{dir:e.dirKey}:null;if(e.as){let t=n.namespaces.get(e.as);if(r&&t)r.alternatives=[t].concat(t.alternatives||[]);n.namespaces.set(e.as,r)}else if(r)n.typeImports.unshift(r)}let e=[...new Set(n.scriptImports.values())],t=this.files.$moduleScripts||new Map,r=n.imports.map(n=>n.isModule?String(n.path):n.dirKey?"dir:"+n.dirKey:null).concat(n.dir?["dir:"+n.dir]:[]);for(let n of r)for(let r of n&&t.get(n)||[]){let n=this.scriptRef(r);if(!e.includes(n))e.push(n)}n.eagerScripts=e.filter(n=>!this.pureScript(n))}importedType(n,e){if(n.qt){let t=S(n.qt);return y.has(e)&&t.types.has(e)&&this.types.get(t.key(e))||null}if(n.module){let t=(this.byName.get(e)||[]).filter(e=>e.module===n.module&&e.qmlVersion!==void 0);if(t.length){let e=h(t,n.version,n=>n.qmlVersion);return e?e.typeRef:null}}let t=n.module?this.modules.get(n.module):this.byDir.get(n.dir),r=t&&t.get(e);return r?r.typeRef:null}scriptUrl(n){let e=i.normalize(n);if(this.scriptUrls.has(e))return this.scriptUrls.get(e);let t=this.files.$qrcUrl?this.files.$qrcUrl(n):null;if(t)return t;let r=i.dirname(e),o=[...this.files.values()].find(n=>n.url&&i.dirname(i.normalize(n.fileName))===r);return R((o?o.url.slice(0,o.url.lastIndexOf("/")+1):"")+i.basename(e))}pureScript(n){if(!this.pureRefs)this.pureRefs=new Map;if(!this.pureRefs.has(n)){let e=[...this.scripts].find(([,e])=>e===n),t=!1;try{t=!!e&&o.existsSync(e[0])&&d(p(e[0]).ast,n=>b.has(n)||n==="Qt")}catch{}this.pureRefs.set(n,t)}return this.pureRefs.get(n)}scriptRef(n){let e=i.normalize(n);if(!this.scripts.has(e))this.scripts.set(e,"$js"+this.scripts.size);return this.scripts.get(e)}warn(n,e,t){this.warnings.push(n.fileName+":"+e+": warning: "+t)}typeOf(n,e=null,t=""){let r=n.lastIndexOf(".");if(r>0){let o=this.typeOf(n.slice(0,r),e,t),i=o&&o.file&&!o.file.inlineOf&&o.file.inlineTypes&&o.file.inlineTypes.get(n.slice(r+1));if(i)return i.typeRef}if(!t&&e&&e.inlineTypes&&e.inlineTypes.has(n))return e.inlineTypes.get(n).typeRef;if(t){let r=e.namespaces.get(t),o=null;for(let e of r?[r].concat(r.alternatives||[]):[])if(o=this.importedType(e,n)||this.transitiveType([e],n))break;return o||(y.has(n)?null:this.types.get(n))||null}if(this.types.has(n)&&!y.has(n))return this.types.get(n);if(!e)return null;for(let t of e.typeImports){let e=this.importedType(t,n);if(e)return e}let o=this.transitiveType(e.typeImports,n);if(o)return o;let i=this.importedType({dir:e.dir},n);if(i)return i;let s=this.byName.get(n);if(!s)return null;if(s.length>1)this.warn(e,0,n+" is not imported and is ambiguous: "+s.map(n=>n.url).join(", ")+", the last one is used");return s[s.length-1].typeRef}transitiveType(n,e){for(let t of n)if(t&&t.qt)for(let n of v(t.qt)){let t=this.importedType({qt:n},e);if(t)return t}return null}splitType(n,e){let t=e.indexOf(".");return t>0&&n.namespaces.has(e.slice(0,t))?[e.slice(0,t),e.slice(t+1)]:["",e]}elementOfSlot(n,e,t){return t===0?e.root:n.elements.find(n=>n.scope===e&&n.slot===t)||null}ownMember(own,n){for(let e of own.propdefs){if(e.name===n)return{kind:"prop",qmlType:e.type,own};if(e.name+"Changed"===n)return{kind:"signal",args:[],own}}for(let e of own.aliases){if(e.name===n)return{kind:"alias",own,alias:e};if(e.name+"Changed"===n)return{kind:"signal",args:[],own}}for(let e of own.signals)if(e.name===n)return{kind:"signal",args:e.args,own};for(let e of own.methods)if(e.name===n)return{kind:"method",own};return null}typeMember(n,e){if(!n)return null;if(n.kind==="builtin"){let t=n.Class.$type,r=t.propByName.get(e);if(r)return{kind:"prop",prop:r,group:r.group,builtin:!0,componentKind:!1};let o=t.signalByName.get(e);return o!==void 0?{kind:"signal",args:t.signalArgs[o]}:n.Class.$qmlAliases&&n.Class.$qmlAliases.includes(e)?{kind:"alias"}:/^[a-z_$]/.test(e)&&e in n.Class.prototype?{kind:"method"}:null}let t=n.file.root;return this.ownMember(t,e)||this.typeMember(t.typeRef,e)}member(n,e){return this.ownMember(n,e)||this.typeMember(n.typeRef,e)}aliasIntermediate(n,e,t){let[r,o]=t.path,i=n.elements.find(n=>n.scope===e.scope&&n.id===r),s=i&&this.member(i,o),a=new Set;while(s?.kind==="alias"&&s.alias?.path.length===2){if(a.has(s.alias))return{};a.add(s.alias);let[n,e]=s.alias.path;i=this.elementById(s.own.scope,n),o=e,s=i&&this.member(i,o)}return{target:i,property:o,member:s}}aliasValueKind(n,e,t){if(t.path.length!==3)return null;let{member:r}=this.aliasIntermediate(n,e,t);return r?.prop?.kind==="color"?"color":D.has(r?.qmlType)?r.qmlType:null}aliasHasBoundIntermediate(n,e,t){if(t.path.length!==3||t.valueKind)return!1;let{target:r,property:o,member:i}=this.aliasIntermediate(n,e,t);if(i?.kind!=="prop"||!i.own)return!1;let s=r.assigns.find(n=>n.name===o)||i.own.assigns.find(n=>n.name===o)||i.own.propdefs.find(n=>n.name===o);return s?.value&&!I(s.value)}attachedMember(n,e,t){return/^[A-Z]/.test(t)&&y.has(t)&&!this.typeOf(t,n)?null:this.member(e,t)}isComponentType(n,e){if(e==="Component")return!0;let t=e?this.typeOf(e,n):null;return!!(t&&t.kind==="builtin"&&(t.Class===r.types.Component||t.Class.prototype instanceof r.types.Component))}derivesFromBuiltin(n,e){let t=r.types[e];if(!t)return!1;for(let e=n.typeRef,r=0;e&&r<64;r++){if(e.kind==="builtin")return e.Class===t||e.Class.prototype instanceof t;e=e.file&&e.file.root&&e.file.root.typeRef}return!1}isComponentProperty(n,e){let t=e.indexOf(".");if(t>0){let r=this.member(n,e.slice(0,t)),o=r&&r.kind==="prop"&&r.builtin&&r.prop.group,i=o&&o.$type&&o.$type.propByName.get(e.slice(t+1));return!!(i&&i.kind==="component")}let r=this.member(n,e);return!r?!1:r.kind==="prop"&&r.builtin?r.prop.kind==="component":r.kind==="prop"&&r.qmlType==="Component"}classRef(n){return n.className||this.use(n.typeRef)}use(n){return n.kind==="qml"?"("+n.ref+"$())":n.ref}computeShadowed(){for(let n of this.files.values())n.shadowed=new Set;for(let n of this.files.values())for(let e of n.elements){let n=e.propdefs.map(n=>n.name).concat(e.aliases.map(n=>n.name));if(n.length)for(let t=e.typeRef,r=0;t&&t.kind==="qml"&&r<64;t=t.file.root.typeRef,r++)for(let e of n){let n=this.typeMember(t,e);!n||n.kind!=="prop"&&n.kind!=="alias"||t.file.shadowed.add(e)}}}shadowRoot(n,e){if(!n.shadowed||!n.shadowed.size)return null;let t=0;for(;e&&e!==n.scopes[0];e=e.parent)t++;return e?"$s"+".$p".repeat(t)+"[0]":null}aliasShadowed(n,e,t){return t.path.length===2&&e.scope===n.scopes[0]&&e.scope.ids.get(t.path[0])===0&&!!n.shadowed&&n.shadowed.has(t.path[1])}scopedRoot(n,e){return"JQ.sv("+e+","+n.typeRef.ref+")"}ownTarget(n,e,t,r){return e===n.root&&n.shadowed&&n.shadowed.has(r)?this.scopedRoot(n,t):t}resolver(n,e,t,r){let o=this.shadowRoot(t,n.scope),i=n=>!!o&&t.shadowed.has(n),s=o=>{if(o==="$self"||o==="$s"||o==="JQ")return null;if(o==="qsTr"&&!this.declaresName(n,o))return"JQ.qsTrIn("+JSON.stringify(this.translationContext(t))+")";let s=0;if(n.scope&&n.scope.ids.has(o))return"$s["+n.scope.ids.get(o)+"]";if(o==="parent")return e+".parent";let a=n=>{let e=this.member(n,o);return e&&(!e.group||!e.group.$handlersOnly)};if(a(r||n))return(!r&&n===t.root&&i(o)?this.scopedRoot(t,e):e)+"."+o;s=0;for(let e=n.scope;e;e=e.parent,s++){if(s>0&&e.ids.has(o))return"$s"+".$p".repeat(s)+"["+e.ids.get(o)+"]";if(e.isDelegate&&(o==="index"||o==="model"||o==="modelData"))return"JQ.mctx($s"+".$p".repeat(s)+")."+o;if(e.root&&e.root!==n&&a(e.root)){let n="$s"+".$p".repeat(s)+"[0]";return(e===t.scopes[0]&&i(o)?this.scopedRoot(t,n):n)+"."+o}}if(o==="Qt")return t.usesScopedQt?t.typeRef.ref+"$qt":"JQ.Qt";if(t.scriptImports&&t.scriptImports.has(o))return"JQ.si("+t.scriptImports.get(o)+","+this.documentScope(t,n)+")";if(t.namespaces.has(o)){let n=t.namespaces.get(o);return"JQ.ns("+JSON.stringify(n&&n.module||"")+")"}let l=this.typeOf(o,t);if(l)return(l.kind==="qml"?l.file.singleton:l.Class.$singleton)?"JQ.singleton("+this.use(l)+")":this.use(l);if(this.moduleScripts.has(o))return"JQ.si("+this.moduleScripts.get(o)+","+this.documentScope(t,n)+")";if(o==="Promise")return"JQ.Promise";if(b.has(o))return null;s=0;for(let e=n.scope;e;e=e.parent,s++)if(e.isDelegate)return"JQ.mrole($s,"+JSON.stringify(o)+")";if(o!=="model"&&o!=="index"&&o!=="modelData"&&(!this.files.$contextNames||!this.files.$contextNames.has(o))&&(!t.nativeNames||!t.nativeNames.has(o)))this.warn(t,n.line,o+" is not found");return"JQ.ctx($s,"+JSON.stringify(o)+")"};s.typeMember=(n,e)=>{if(!/^[A-Z]/.test(e))return null;let r=this.typeOf(n,t);if(!r||!this.hasEnum(r,e))return null;let o=s(n);return o&&o.startsWith("JQ.singleton(")?this.use(r)+"."+e:null},s.qualifiedMember=(o,i)=>{if(!t.namespaces.has(o)||!/^[A-Z]/.test(i)||n.scope&&n.scope.ids.has(o))return null;let s=this.typeOf(i,t,o);if(!s)return null;let a=this.member(r||n,i);return a&&a.kind==="prop"&&a.group&&!a.group.$handlersOnly?e+"."+i:(s.kind==="qml"?s.file.singleton:s.Class.$singleton)?"JQ.singleton("+this.use(s)+")":this.use(s)};if(o)s.shadow={names:t.shadowed,root:o,selfIsRoot:!r&&n===t.root,cls:t.typeRef.ref};s.isQmlMethod=(e,o)=>{if(e===null||r||i(o))return!1;let s=e==="self"?n:n.scope&&this.elementOfSlot(t,n.scope,e),a=s&&this.member(s,o);return!!a&&(a.kind==="method"||a.kind==="signal")&&!!a.own};if(t.usesScopedQt)s.callingContext=()=>({qt:t.typeRef.ref+"$qt",scope:"$s",ids:this.scopeInfo(t,n.scope)});return s}hasEnum(n,e){if(!/^[A-Z]/.test(e))return!1;for(let t=n;t;t=t.kind==="qml"?t.file.root.typeRef:null){if(t.kind!=="qml")return!!t.Class&&Object.prototype.hasOwnProperty.call(t.Class,e)&&"function"!=typeof t.Class[e];for(let n of t.file.root.enums||[])if(n.name===e||Object.prototype.hasOwnProperty.call(n.values||{},e))return!0}return!1}translationContext(n){let e=n.inlineOf||n;return i.basename(String(e.fileName||e.name||""),".qml")}declaresName(n,e){for(let t=n.scope;t;t=t.parent)if(t.ids.has(e))return!0;return!!this.member(n,e)}documentScope(n,e){let t=0;for(let r=e.scope;r&&r!==n.scopes[0];r=r.parent)t++;return"$s"+".$p".repeat(t)}fn(n,e,t,r,o,i,a){let l=r&&r[0]==="block",u=n.fileName+":"+e.line,{code:f}=s(t,l,o,this.resolver(e,i,n,a),u);return this.defineFn(n,f)}defineFn(n,e){let t=n.typeRef.ref+"$f"+ ++this.functionCount;return this.fnCodes.push(e),this.out.push("const "+t+"="+""+(this.fnCodes.length-1)+""+";"),t}sharedFunctions(n){let e=new Map;for(let n of this.fnCodes)e.set(n,(e.get(n)||0)+1);let t=new Map,r=[],o=n.replace(w,(n,o)=>{let i=this.fnCodes[o];if(e.get(i)<2||E.test(i))return i;if(!t.has(i))t.set(i,"$F"+t.size),r.push("const "+t.get(i)+"="+i+";");return t.get(i)});return r.join(`
`)+`
`+o}scopeInfo(n,e){let t=n.typeRef.ref+"$sc"+e.index;if(!n.$scopeInfos)n.$scopeInfos=new Set;if(!n.$scopeInfos.has(t)){n.$scopeInfos.add(t);let r=e.parent?this.scopeInfo(n,e.parent):"null";this.out.push("const "+t+"={ids:"+JSON.stringify(Object.fromEntries(e.ids))+",delegate:"+e.isDelegate+",parent:"+r+"};")}return t}scopeNames(n,e){if(!e.ids.size)return"";let t=n.typeRef.ref+"$n"+e.index;if(!n.$scopeNames)n.$scopeNames=new Set;if(!n.$scopeNames.has(t)){n.$scopeNames.add(t);let r=[...e.ids].map(([n,e])=>(g.test(n)?n:JSON.stringify(n))+":"+e).join(",");this.out.push("const "+t+"={ids:{"+r+"}};")}return"$s.$i="+t+";"}resolveTypes(n){this.resolveNew(n,n.elements.filter(n=>!n.typeRef)),n.typeRef.base=n.root.typeRef}expandElementValues(n){let e=n.elements.slice();while(e.length){let t=e.shift();for(let r of t.assigns){if(r.elementNode&&!r.element){let o=this.isComponentProperty(t,r.name)&&!this.isComponentType(n,r.elementNode[1]),i=n.elements.length;r.element=n.elementValue(r.elementNode,t.scope,null,o),r.asComponent=o;let s=n.elements.slice(i);this.resolveNew(n,s),e.push(...s)}if(r.elementNodes&&!r.elements){let o=n.elements.length;r.elements=r.elementNodes.map(e=>n.elementValue(e,t.scope,t,!1));let i=n.elements.slice(o);this.resolveNew(n,i),e.push(...i)}}for(let r of t.propdefs)if(r.elementNode&&!r.element){let o=r.type==="Component"&&r.elementNode[1]!=="Component",i=n.elements.length;r.element=n.elementValue(r.elementNode,t.scope,null,o),r.asComponent=o;let s=n.elements.slice(i);this.resolveNew(n,s),e.push(...s)}}}resolveNew(n,e){for(let t of e){let[e,r]=this.splitType(n,t.type);t.type=r;let o=this.typeOf(r==="ListElement"?"QtObject":r,n,e);if(!o){let i={line:t.line,col:t.col},s="type "+t.type+" is not found, Item is used",a=e?n.namespaces.get(e):null;if(a&&a.dir!==void 0)this.report(n,0,i,"Type "+e+"."+r+" unavailable",s,{line:-1,col:-1,message:"No such file or directory"});else{let t=!e&&r.indexOf(".")>0?r+" - "+r.slice(0,r.indexOf("."))+" is neither a type nor a namespace":(e?e+".":"")+r+" is not a type";this.report(n,2,i,t,s)}o=this.typeOf("Item")}t.typeRef=o}}emitClass(n,e,t,r){e.className=t;let o=this.use(e.typeRef);r?this.out.push(t+"=class "+t+" extends "+o+"{constructor(p"+(n.elements.length>=32?",$skip":"")+"){super(p);"+(n.elements.length>=32?"if($skip!=="+t+"$build)":"")+t+"$build(this)}}"):this.out.push("class "+t+" extends "+o+"{}");let i=[];for(let n of e.propdefs){let e=T[n.type]||(/^list\s*</.test(n.type)?"list":"var");i.push(JSON.stringify(n.name)+":"+(n.readonly?"{kind:"+JSON.stringify(e)+",readonly:true}":JSON.stringify(e)))}let s=e.signals.map(n=>n.name+"("+n.args.join(",")+")");for(let n of e.aliases)s.push(n.name+"Changed");this.out.push("JQ.defineType("+t+",{props:{"+i.join(",")+"},qml:1,signals:"+JSON.stringify(s)+"});"+t+'.$scopeKey="$s_'+t+'";');for(let n of e.enums){for(let e of Object.keys(n.values||{}))this.out.push(t+"."+e+"="+JSON.stringify(n.values[e])+";");this.out.push(t+"."+n.name+"="+JSON.stringify(n.values||{})+";")}for(let n of e.aliases){let r=this.typeMember(e.typeRef,n.name);if(r&&(r.kind==="method"||r.kind==="signal")&&r.own)this.out.push("JQ.hideMethod("+t+","+JSON.stringify(n.name)+");")}let a=[],f=[];for(let r of e.aliases){let o=e.scope.ids.get(r.path[0]);if(o===void 0)continue;let i="this.$s_"+t+"["+o+"]",s=this.aliasShadowed(n,e,r);if(r.path.length===1)this.out.push("Object.defineProperty("+t+".prototype,"+JSON.stringify(r.name)+",{get(){return "+i+"},configurable:true});");else{let l=r.path.slice(1),u=s?this.scopedRoot(n,i):[i].concat(l.slice(0,-1)).join("."),c=l[l.length-1];r.valueKind=this.aliasValueKind(n,e,r);let p=i+","+[l[0],c,r.valueKind].map(n=>JSON.stringify(n)).join(","),d=r.valueKind?"JQ.readAliasField("+p+")":u+"."+c;if(!r.valueKind&&l.length===2)d="JQ.engine.readNestedAlias(this,"+t+".SIGNAL_"+r.name+"Changed,"+i+","+JSON.stringify(l[0])+","+JSON.stringify(c)+")";let m=r.valueKind?"JQ.writeAliasField("+p+",v)":u+"."+c+"=v";this.out.push("Object.defineProperty("+t+".prototype,"+JSON.stringify(r.name)+",{get(){return "+d+"},set(v){"+m+"},configurable:true});");if(x.has(c)){f.push(JSON.stringify(r.name)+":(o)=>[o.$s_"+t+"["+o+"]"+l.slice(0,-1).map(n=>"."+n).join("")+","+JSON.stringify(c)+"]");continue}let _="o.$s_"+t+"["+o+"]",h=r.valueKind?"list?null:JQ.aliasFieldTarget("+_+","+JSON.stringify(l[0])+","+JSON.stringify(c)+","+JSON.stringify(r.valueKind)+")":"JQ.aliasTarget("+_+l.slice(0,-1).map(n=>"."+n).join("")+","+JSON.stringify(c)+",list"+(s?","+n.typeRef.ref:"")+")";a.push(JSON.stringify(r.name)+":(o,list)=>"+h)}}let c=e.defaultAlias;if(r&&N(c)){let n=e.scope.ids.get(c.path[0]),r=c.path.slice(1,-1).map(n=>"."+n).join("");if(n!==void 0)this.out.push(t+".$defaultParent=(o)=>o.$s_"+t+"["+n+"]"+r+";")}else if(r&&c&&c.path.length>=2&&e.scope.ids.get(c.path[0])!==void 0)this.out.push(t+".$defaultAssign=(o,c)=>JQ.aliasAssign(o,"+JSON.stringify(c.name)+",c);");if(f.length)this.out.push(t+".$listAliases=Object.assign({},"+o+".$listAliases,{"+f.join(",")+"});");if(a.length)this.out.push(t+".$aliases=Object.assign({},"+o+".$aliases,{"+a.join(",")+"});");if(e.aliases.length)this.out.push(t+".$qmlAliases=("+o+".$qmlAliases||[]).concat("+JSON.stringify(e.aliases.map(n=>n.name))+");");let p=e.propdefs.filter(n=>n.required&&!n.value&&!n.elementNode).map(n=>n.name).concat(e.requiredNames||[]);if(p.length)this.out.push(t+".$qmlRequired=("+o+".$qmlRequired||[]).concat("+JSON.stringify(p)+");");let d=null;if(this.derivesFromBuiltin(e,"TestCase")){d=new Set(["wait","tryCompare","tryVerify","waitForRendering","waitForItemPolished"]);for(let t=!0;t;){t=!1;for(let r of e.methods)if(!d.has(r.name)&&u(r.raw,d,n.fileName+":"+r.line))d.add(r.name),t=!0}}for(let r of e.methods){let o="const $self=this,$s=this.$s_"+t+";",i=l(r.raw,o,this.resolver(e,"$self",n),n.fileName+":"+r.line,d),s=/function\s*[\w$]*\s*\(([^)]*)\)/.exec(r.raw),a=s?s[1].split(",").map(n=>n.trim().split(/[\s=]/)[0]).filter(Boolean):[];this.out.push("JQ.defineMethod("+t+","+JSON.stringify(r.name)+","+i+(a.length?","+JSON.stringify(a):"")+");")}}applyMembers(n,e,t,o){let i=this.classRef(e);if(e.className&&(e.methods.length||e.aliases.length))this.current.push(t+".$s_"+e.className+"=$s;");if(n.url)this.current.push(t+".$qmlUrl="+JSON.stringify(n.url)+";");if(n.url&&this.inherits(e,r.types.Loader))this.current.push(t+".$base="+JSON.stringify(n.url)+";");if(e.scope&&(e===n.root||e.scope.root===e||e.$bodyFunction)){let n=e.assigns.map(n=>n.name);if(n.length)this.current.push("if("+t+".constructor.$qmlRequired)"+t+".$provided=("+t+".$provided||[]).concat("+JSON.stringify(n)+");")}let s=[],a=[],l=(n,e,t,r,o)=>{let i=this.current.length;o(),n.push({at:e,kind:t,group:r,code:this.current.splice(i)})},u=n=>n?n.line*1e5+(n.col||0):0;for(let r of e.propdefs){let a=i+"."+r.name.toUpperCase(),f=u(r.declAt||r.nameAt);if(r.element){l(s,f,"named",null,()=>{let e=this.elementExpr(n,r.element,r.asComponent,o);r.asComponent?this.current.push(t+".$write("+a+","+e+");"):this.current.push(t+".$write("+a+",JQ.ownValue("+t+","+e+"));")});continue}r.value&&l(s,f,"named",null,()=>this.assignValue(n,e,t,r.name,r.value,r.raw,a,null,r.readonly))}for(let i of e.assigns){let f=u(i),c=i.name.split(".");if(c.length>2&&n.namespaces.has(c[0])&&/^[A-Z]/.test(c[1])&&this.typeOf(c[1],n,c[0]))i.name=c.slice(1).join("."),i.qualified=!0;if(i.element){let r=(this.member(e,i.name.split(".")[0])||{}).kind==="alias",a=r&&i.name.indexOf(".")<0?"JQ.aliasAssign("+t+","+JSON.stringify(i.name)+","+this.elementExpr(n,i.element,i.asComponent,o)+");":i.asComponent?this.assignTarget(n,e,t,i.name)+"="+this.elementExpr(n,i.element,!0,o)+";":this.assignTarget(n,e,t,i.name)+"=JQ.ownValue("+t+","+this.elementExpr(n,i.element,!1,o)+");";r?o.push(a):l(s,f,"named",null,()=>this.current.push(a));continue}if(i.elements){let r=this.member(e,i.name);if(r?.kind==="alias"){let e=i.elements.map(e=>this.emitElement(n,e,"null",o));o.push("JQ.aliasAssign("+t+","+JSON.stringify(i.name)+",["+e.join(",")+"],true);");continue}l(s,f,"named",null,()=>{let s=r&&r.qmlType&&/^list\s*</.test(r.qmlType),a=i.elements.map(e=>s?"JQ.ownValue("+t+","+this.emitElement(n,e,"null",o)+")":this.emitElement(n,e,t,o));if(r&&r.kind==="prop"&&(k.has(i.name)||s))this.current.push(this.ownTarget(n,e,t,i.name)+"."+i.name+"=["+a.join(",")+"];")});continue}let p=i.name.split("."),d=i.qualified?this.member(e,p[0]):this.attachedMember(n,e,p[0]),m="named",_=null;if(p.length===1&&d&&d.kind==="alias")m="alias";else if(p.length>1&&d&&d.kind==="prop"&&d.group&&!this.inherits(e,r.types.PropertyChanges))m=/^[A-Z]/.test(p[0])?"attached":"group",_=p[0];l(m==="named"?s:a,f,m,_,()=>this.assignProperty(n,e,t,i))}s.sort((n,e)=>e.at-n.at);for(let n of s)this.current.push(...n.code);e.$lateMembers=a;if(e.$subAssigns){for(let[n,r]of e.$subAssigns)o.push("JQ.subAssign("+t+","+JSON.stringify(n)+",["+r.join(",")+"],$s);");e.$subAssigns=null}for(let r of e.handlers)this.emitHandler(n,e,t,r,o);for(let r of e.aliases){if(r.path.length<2||this.aliasHasBoundIntermediate(n,e,r))continue;let s=e.scope.ids.get(r.path[0]);if(s===void 0)continue;let a="$s["+s+"]"+(r.valueKind?"":r.path.slice(1,-1).map(n=>"."+n).join("")),l=r.valueKind?r.path[1]:r.path[r.path.length-1];o.push("JQ.forwardAliasProperty("+a+","+JSON.stringify(l)+","+t+","+i+".SIGNAL_"+r.name+"Changed"+(this.aliasShadowed(n,e,r)?","+n.typeRef.ref:"")+");")}}lateMembers(n){let e=n.$lateMembers;n.$lateMembers=null;if(!e||!e.length)return;let t=n=>{let t=new Map;for(let r of e)if(r.kind===n){if(!t.has(r.group))t.set(r.group,[]);t.get(r.group).push(r)}let r=Array.from(t.values());return r.sort((n,e)=>Math.min(...e.map(n=>n.at))-Math.min(...n.map(n=>n.at))),r.flatMap(n=>n.sort((n,e)=>e.at-n.at))},r=e.filter(n=>n.kind==="alias").sort((n,e)=>e.at-n.at);for(let n of[...t("attached"),...t("group"),...r])this.current.push(...n.code)}assignTarget(n,e,t,r){let o=r.split(".");return this.ownTarget(n,e,t,o[0])+o.map(n=>g.test(n)?"."+n:"["+JSON.stringify(n)+"]").join("")}assignProperty(n,e,t,o){if(this.inherits(e,r.types.PropertyChanges)&&(!this.member(e,o.name)||e.type==="ParentChange"&&o.name==="parent")){this.assignChange(n,e,t,o);return}let i=o.name.split(".");if(i.length===1){let r=this.member(e,o.name);if(!r){this.report(n,2,o.nameAt||o,'Cannot assign to non-existent property "'+o.name+'"',e.type+"."+o.name+" is not found");return}if(r.kind==="alias"){this.assignAlias(n,e,t,o);return}let i=this.classRef(e)+"."+o.name.toUpperCase();this.assignValue(n,e,t,o.name,o.value,o.raw,i,null);return}if(i.length===2){let r=o.qualified?this.member(e,i[0]):this.attachedMember(n,e,i[0]);if(r&&(r.kind==="alias"||r.kind==="prop"&&!r.group)){let t=I(o.value)?"["+JSON.stringify(i[1])+",false,("+f(o.raw)+`
)]`:"["+JSON.stringify(i[1])+",true,"+this.fn(n,e,o.raw,o.value,"$self,$s","$self")+"]",r=e.$subAssigns||(e.$subAssigns=new Map);if(!r.has(i[0]))r.set(i[0],[]);r.get(i[0]).push(t);return}if(r&&r.kind==="prop"&&r.group){let s=r.group,a=this.classRef(e)+".$type.propByName.get("+JSON.stringify(i[0])+").group";if(!s.$type.propByName.get(i[1])){this.report(n,2,o.nameAt||o,'Cannot assign to non-existent property "'+i[1]+'"',e.type+"."+o.name+" is not found");return}this.assignValue(n,e,t+"."+i[0],i[1],o.value,o.raw,a+"."+i[1].toUpperCase(),t);return}}if(i.length===3){let r=o.qualified?this.member(e,i[0]):this.attachedMember(n,e,i[0]),s=r&&r.kind==="prop"&&r.group,a=s&&s.$type.propByName.get(i[1]);if(a&&a.group){if(!a.group.$type.propByName.get(i[2])){this.report(n,2,o.nameAt||o,'Cannot assign to non-existent property "'+i[2]+'"',e.type+"."+o.name+" is not found");return}let r=this.classRef(e)+".$type.propByName.get("+JSON.stringify(i[0])+").group.$type.propByName.get("+JSON.stringify(i[1])+").group";this.assignValue(n,e,t+"."+i[0]+"."+i[1],i[2],o.value,o.raw,r+"."+i[2].toUpperCase(),t);return}}let s=i[0],a=e.type+"."+o.name+" is not supported yet";/^[A-Z]/.test(s)&&!this.typeOf(s,n)?this.report(n,2,o,"Non-existent attached object",a):/^[a-z]/.test(s)&&!this.member(e,s)?this.report(n,2,o,'Cannot assign to non-existent property "'+s+'"',a):this.warn(n,o.line,a)}report(n,e,t,r,o){this.warn(n,t?t.line:0,o||r)}isQmlType(n){return!!n&&(n.kind==="qml"||!!n.compiledQml)}signalMember(n,e){let t=this.member(n,e);if(t&&t.kind==="signal")return t;for(let t=n.typeRef;t;t=t.kind==="qml"?t.file.root.typeRef:null){if(t.kind==="builtin"){let n=t.Class.$type.signalByName.get(e);return n===void 0?null:{kind:"signal",args:t.Class.$type.signalArgs[n]}}let n=this.ownMember(t.file.root,e);if(n&&n.kind==="signal")return n}return null}inherits(n,e){for(let t=n.typeRef;t;t=t.kind==="qml"?t.file.root.typeRef:null)if(t.kind==="builtin")return t.Class===e||t.Class.prototype instanceof e;return!1}idExpr(n,e){let t=0;for(let r=n.scope;r;r=r.parent,t++)if(r.ids.has(e))return{expr:"$s"+".$p".repeat(t)+"["+r.ids.get(e)+"]",scope:r};return null}elementById(n,e,t){let r=this.idExpr(e,t);return r?n.elements.find(n=>n.id===t&&n.scope===r.scope)||null:null}assignChange(n,e,t,r){let o=r.name.split("."),i="null",s=r.name,a=null,l=o.length>1?this.idExpr(e,o[0]):null;if(l)i=l.expr,s=o.slice(1).join("."),a=this.elementById(n,e,o[0]);else{let t=e.assigns.find(n=>n.name==="target"&&n.value),r=t&&(t.value[0]==="stat"?t.value[1]:t.value);if(r&&r[0]==="name")a=this.elementById(n,e,r[1])}if(I(r.value)){this.current.push(t+".$change("+i+","+JSON.stringify(s)+",false,("+f(r.raw)+`
));`);return}let u=this.fn(n,e,r.raw,r.value,"$self,$s","$self",a);this.current.push(t+".$change("+i+","+JSON.stringify(s)+",true,"+u+",$s);")}assignAlias(n,e,t,r){if(I(r.value)){this.current.push(this.ownTarget(n,e,t,r.name)+"."+r.name+"=("+f(r.raw)+`
);`);return}let o=this.fn(n,e,r.raw,r.value,"$self,$s","$self");this.current.push("JQ.bindAlias("+t+","+JSON.stringify(r.name)+","+o+",$s);")}assignValue(n,e,t,r,o,i,s,a,l){let u=this.member(e,r);if(u&&u.builtin&&u.prop.kind==="script"){let r=this.fn(n,e,i,o,"$self,$s","$self");this.current.push(t+".$write("+s+",{fn:"+r+",scope:$s});");return}if(I(o)){l?this.current.push(t+".$write("+s+",("+f(i)+`
));`):this.current.push((a?t:this.ownTarget(n,e,t,r))+"."+r+"=("+f(i)+`
);`);return}let c=this.fn(n,e,i,o,"$self,$s","$self");this.current.push(t+".$bind("+s+","+c+",$s"+(a?","+a:"")+");")}emitHandler(n,e,t,r,o){let i=r.name,s=r.value,l=s&&(s[0]==="function"||s[0]==="stat"&&s[1]&&(s[1][0]==="arrow"||s[1][0]==="function"))?"function":s&&s[0]==="block"?"block":"stat",u=n.fileName+":"+r.line;if(i==="Component.onCompleted"||i==="Component.onDestruction"){let o=a(r.raw,l,"$self,$s",[],this.resolver(e,"$self",n),u),s=this.defineFn(n,o);this.current.push(t+".$on(JQ.QtObject."+(i==="Component.onCompleted"?"SIGNAL_completed":"SIGNAL_destruction")+","+s+",$s);");if(i==="Component.onCompleted")this.current.push("JQ.engine.scheduleCompleted("+t+");");return}if(i.indexOf(".")>=0){let[o,s]=i.split("."),f=this.attachedMember(n,e,o),c=f&&f.kind==="prop"&&f.group,p=s.length>2?s[2].toLowerCase()+s.slice(3):"",d=c&&c.$type.signalByName.get(p);if(d==null||!/^on[A-Z]/.test(s)){let e="attached handler "+i+" is not supported yet";!c&&/^[A-Z]/.test(o)&&!this.typeOf(o,n)?this.report(n,2,r,"Non-existent attached object",e):this.warn(n,r.line,e);return}let m=a(r.raw,l,"$self,$s",c.$type.signalArgs[d]||[],this.resolver(e,"$self",n),u),_=this.defineFn(n,m);this.current.push("JQ.handleGroup("+t+"."+o+","+d+","+_+",$s,"+t+");");return}if(this.isConnections(e)){let o=i[2].toLowerCase()+i.slice(3),s=l==="function"?[]:this.connectionsSignalArgs(e,o),f=a(r.raw,l,"$self,$s",s,this.resolver(e,"$self",n),u),c=this.defineFn(n,f);this.current.push(t+".$handle("+JSON.stringify(o)+","+c+",$s"+(r.declaredFunction?",true":"")+");");return}let f=i[2].toLowerCase()+i.slice(3),c=this.signalMember(e,f);if(!c||c.kind!=="signal"){this.report(n,2,r,'Cannot assign to non-existent property "'+i+'"',e.type+" has no signal "+f);return}let p=a(r.raw,l,"$self,$s",c.args||[],this.resolver(e,"$self",n),u),d=this.defineFn(n,p);this.current.push(t+".$on("+this.classRef(e)+".SIGNAL_"+f+","+d+",$s);")}isConnections(n){for(let e=n.typeRef;e;e=e.kind==="qml"?e.file.root.typeRef:null)if(e.kind==="builtin")return e.Class===r.types.Connections||e.Class.prototype instanceof r.types.Connections;return!1}connectionsSignalArgs(n,e){let t=n.parent,r=n.assigns.find(n=>n.name==="target");if(r){t=null;let e=(r.raw||"").trim();for(let r=n.scope;r&&!t;r=r.parent)if(r.ids.has(e))t=n.scope&&this.elementById(r,e);if(e==="parent")t=n.parent}if(!t)return[];let o=this.member(t,e);return o&&o.kind==="signal"&&o.args||[]}elementById(n,e){for(let t of this.files.values())for(let r of t.elements)if(r.scope===n&&r.id===e)return r;return null}prepareConnections(n){for(let e of n.elements){if(!this.isConnections(e))continue;let n=e.methods.filter(n=>/^on[A-Z]/.test(n.name));if(!e.handlers.some(n=>!n.name.includes(".")))for(let t of n)e.handlers.push({name:t.name,value:["function"],raw:t.raw.replace(/^function\s+[\w$]+\s*\(/,"function("),line:t.line,declaredFunction:!0})}}elementClass(n,e){if(!e.className&&e.hasMembers())this.emitClass(n,e,n.typeRef.ref+"$e"+e.index,!1);if(e.type==="Component"&&e.componentBody)this.prepareBody(n,e.componentBody)}prepareBody(n,e){if(e.$prepared)return;e.$prepared=!0;for(let t of n.elements)if(t.scope===e.scope)this.elementClass(n,t)}emitElement(n,e,t,o,i=!0){let s="e"+e.index;this.isQmlType(e.typeRef)?this.current.push("const "+s+"=JQ.make("+this.classRef(e)+",$s);"):this.current.push("const "+s+"=new "+this.classRef(e)+"(null);");if(n.elements.length>=32)this.current.push({checkpoint:s});if(e.slot>=0)this.current.push("$s["+e.slot+"]="+s+";"+(e.slot>0?s+".$idScope=$s;":""));let a=this.shadowRoot(n,e.scope);if(a&&this.inherits(e,r.types.Binding))this.current.push(s+".$ctxType="+n.typeRef.ref+";"+s+".$ctxRoot="+a+";");if(e.type==="Component"&&e.componentBody)this.current.push(s+".$build=($parent,$ctx,$steps)=>"+this.bodyFunction(n,e.componentBody)+"($parent,$s,$ctx,$steps);");this.applyMembers(n,e,s,o),this.emitChildren(n,e,s,o,this.classRef(e)),this.lateMembers(e);if(t!=="null")this.current.push(s+".$setParent("+t+","+i+");");return s}emitChildren(n,e,t,o,i){let s=e.children;if(!s.length)return;if(e.typeRef.name==="ListModel"||e.typeRef.base&&e.typeRef.base.name==="ListModel")if(s.every(n=>n.type==="ListElement")){this.current.push(t+".$init(["+s.map(e=>this.listElement(n,e)).join(",")+"]);");return}let a=e.typeRef.kind==="builtin"&&e.typeRef.Class.$defaultProperty;if(a&&s.length===1&&this.isComponentProperty(e,a)&&this.isComponentType(n,s[0].type)){o.push(t+"."+a+"="+this.elementExpr(n,s[0],!1,o)+";");return}if(a&&s.length===1&&this.isComponentProperty(e,a)&&!this.isComponentType(n,s[0].type)){let r=s[0];if(!r.$asDelegate)r.$asDelegate=!0,n.reparentToScope(r,n.newScope(e.scope,!0));o.push(t+"."+a+"="+this.elementExpr(n,r,!0,o)+";");return}if(this.hasDefaultAssign(e.typeRef)){for(let e of s){if(e.onProp){let r=this.emitElement(n,e,t,o);this.current.push(r+".$setTarget("+t+","+JSON.stringify(e.onProp)+");");continue}let r=this.emitElement(n,e,"null",o);this.current.push("JQ.defaultAssign("+i+","+t+","+r+");")}return}let l=t;if(this.hasDefaultParent(e.typeRef))l=t+"$d",this.current.push("const "+l+"=JQ.defaultParent("+i+","+t+");");for(let i of s){if(i.onProp){let e=this.emitElement(n,i,t,o);this.current.push(e+".$setTarget("+t+","+JSON.stringify(i.onProp)+");");continue}let s=l!==t&&this.inherits(e,r.types.Item)&&!this.inherits(i,r.types.Item)?t:l;this.emitElement(n,i,s,o)}}hasDefaultAssign(n){for(let e=n;e;e=e.kind==="qml"?e.file.root.typeRef:null){if(e.kind==="builtin")return!1;let n=e.file.root.defaultAlias;if(n&&n.path.length>=2)return!N(n);if(e.file.root.propdefs.some(n=>n.defaultProp))return!1}return!1}hasDefaultParent(n){for(let e=n;e;e=e.kind==="qml"?e.file.root.typeRef:null){if(e.kind==="builtin")return!!e.Class.$defaultParent;let n=e.file.root.defaultAlias;if(n&&n.path.length>=2)return N(n)}return!1}listElement(n,e){let t=[];for(let r of e.assigns)if(r.elementNodes){let o=r.elementNodes.map(t=>this.listElement(n,n.elementValue(t,e.scope,null,!1)));t.push(JSON.stringify(r.name)+":["+o.join(",")+"]")}else if(r.raw!==void 0)t.push(JSON.stringify(r.name)+":("+f(r.raw)+`
)`);return"{"+t.join(",")+"}"}elementExpr(n,e,t,r){if(t)return"new JQ.types.Component(null,($parent,$ctx,$steps)=>"+this.bodyFunction(n,e)+"($parent,$s,$ctx,$steps))";return this.elementClass(n,e),this.emitElement(n,e,"null",r)}emitBuilder(n,e,t,r=null){let o=r?"$root":"$parent,$ps,$ctx",i=e.filter(n=>n.checkpoint).length>=32,s=e.map(n=>n.checkpoint?i?"yield "+n.checkpoint+";":"":n).join(""),a="return "+t+"}";if(!i){this.out.push("function "+n+"("+o+"){"+s+a);return}this.out.push("function* "+n+"$steps("+o+"){"+s+a),this.out.push("function "+n+"("+o+",$steps){const it="+n+"$steps("+o+");if($steps)return it;let r;do{r=it.next()}while(!r.done);return r.value}");if(r)this.out.push(r+".$incubate=function*($parent){const root=new "+r+"(null,"+n+");yield root;yield* "+n+"$steps(root);if($parent)root.$setParent($parent);return root}")}bodyFunction(n,e){if(e.$bodyFunction)return e.$bodyFunction;this.prepareBody(n,e);let t=n.typeRef.ref+"$b"+e.index;e.$bodyFunction=t;let r=this.current;this.current=[];let o=[],i=e.scope.slots;this.current.push("const $s=new Array("+i+");$s.$p=$ps;$s.$ctx=$ctx||null;$s.$n=JQ.engine.nextScope();"+this.scopeNames(n,e.scope)),this.emitElement(n,e,"$parent",o,!1),this.current.push("e"+e.index+".$own=$s;");let s=this.current.concat(o);return this.current=r,this.emitBuilder(t,s,"e"+e.index),t}prepareDelegates(n){for(let e of n.elements.slice()){let t=e.typeRef&&e.typeRef.kind==="builtin"&&e.typeRef.Class.$defaultProperty;if(!t||e.children.length!==1||!this.isComponentProperty(e,t))continue;let r=e.children[0];if(!this.isComponentType(n,r.type)&&!r.$asDelegate)r.$asDelegate=!0,n.reparentToScope(r,n.newScope(e.scope,!0))}}emitFile(n,e=!1){let t=n.typeRef.ref,r=n.root;this.prepareDelegates(n),this.out.push("// ---- "+n.fileName);let o=JSON.stringify(n.url||n.name+".qml");if(e)this.out.push("let "+t+"=null;");else{this.out.push("let "+t+"=null;function "+t+"$(){return "+t+"||"+t+"$init()}"+t+"$.$lazy=true;");if(!n.inlineOf)this.out.push("JQ.files["+o+"]="+t+"$;");for(let e of n.urlAliases||[])if(!this.files.has(e))this.out.push("JQ.files["+JSON.stringify(e)+"]="+t+"$;");if(n.module&&!n.inlineOf)this.out.push(t+"$.$qmlModule="+JSON.stringify(n.module)+";"+t+"$.$qmlName="+JSON.stringify(n.name)+";"+t+"$.$qmlVersion="+JSON.stringify(n.qmlVersion)+";");if(n.module&&!n.inlineOf)this.out.push("JQ.qmlModule("+JSON.stringify(n.module)+")["+JSON.stringify(n.name)+"]="+t+"$;")}let i=this.out.length;this.emitClass(n,r,t,!0);if(!e)this.out.push(t+".$typeName="+JSON.stringify(n.name)+";");if(n.usesScopedQt)this.out.push("const "+t+"$qt=JQ.Qt.$at("+o+");");if(n.singleton)this.out.push(t+".$singleton=true;");this.prepareBody(n,r),this.current=[];let s=[];this.current.push("const $s=new Array("+r.scope.slots+");$s[0]=$root;$root.$own=$s;$s.$n=JQ.engine.nextScope();"+(e?"$s.$p=JQ.Qt.$qmlCaller;":"")+this.scopeNames(n,r.scope));if(n.eagerScripts&&n.eagerScripts.length)this.current.push("JQ.inContext($root);JQ.sis($s,["+n.eagerScripts.join(",")+"]);");this.applyMembers(n,r,"$root",s),this.emitChildren(n,r,"$root",s,this.use(r.typeRef)),this.lateMembers(r);let a=this.current.concat(s);this.emitBuilder(t+"$build",a,"$root",t);let l=this.out.splice(i);e?this.out.push(l.join(`
`)+`
return `+t):this.out.push("function "+t+"$init(){"+l.join(`
`)+`
return `+t+"}")}generate(){for(let n of this.files.values())this.resolveTypes(n);for(let n of this.files.values())this.expandElementValues(n);for(let n of this.files.values())this.prepareConnections(n);this.computeShadowed();for(let n of this.files.values())m(this,n,!1);let n={isGlobal:n=>b.has(n)||n==="Qt",importRef:(n,e)=>{if(n.file){let t=i.resolve(i.dirname(e),n.target);if(!this.scriptUrls.has(i.normalize(t)))this.scriptUrls.set(i.normalize(t),R(this.scriptUrl(e).replace(/[^/]*$/,"")+n.target));return this.scriptRef(t)}return"JQ.ns("+JSON.stringify(this.modules.has(n.target)?n.target:"")+")"}};for(let[e,t]of this.scripts)o.existsSync(e)?this.out.push(c(t,e,this.scriptUrl(e),n)):this.out.push("const "+t+'=JQ.script("",true,()=>({}),()=>[]);');for(let[n,e]of this.files.$moduleScripts||[])if(!n.startsWith("dir:"))this.out.push("JQ.moduleScripts["+JSON.stringify(n)+"]=["+e.map(n=>this.scriptRef(n)).join(",")+"];");for(let n of this.files.values())this.emitFile(n);return this.sharedFunctions(this.out.join(`
`))}}n.exports={Codegen:F,TypeRef:O}},908(n,e,t){let r=t(632),{colorWrites:o}=t(234),{forIn:i}=t(523),s=new Map;function a(n){let e=s.get(n);if(e)return e.clone(!0);let t=r.parse("("+n+")").body[0].body;return s.set(n,t),t.clone(!0)}function l(n){let e="",t=null;for(let r=0;r<n.length;r++){let o=n[r];if(t){if(o==="\\"){e+=o+n[++r];continue}if(o===`
`){e+="\\n";continue}if(o===t)t=null}else if(o==='"'||o==="'")t=o;else{if(o==="/"&&n[r+1]==="/"){let t=n.indexOf(`
`,r);if(t<0)t=n.length;e+=n.slice(r,t),r=t-1;continue}if(o==="/"&&n[r+1]==="*"){let t=n.indexOf("*/",r+2);t=t<0?n.length:t+2,e+=n.slice(r,t),r=t-1;continue}}e+=o}return e}function u(n){if(n.indexOf(" as ")<0)return n;let e="",t=null;for(let r=0;r<n.length;r++){let o=n[r];if(t){e+=o;if(o==="\\"){e+=n[++r];continue}if(o===t)t=null;continue}if(o==='"'||o==="'"||o==="`"){t=o,e+=o;continue}if(o==="/"&&(n[r+1]==="/"||n[r+1]==="*")){let t=n[r+1]==="/"?n.indexOf(`
`,r):n.indexOf("*/",r+2)+2;if(t<=0)t=n.length;e+=n.slice(r,t),r=t-1;continue}if(o==="a"&&n[r+1]==="s"&&/\s/.test(n[r-1]||"")&&/\s/.test(n[r+2]||"")){let t=e.replace(/\s+$/,""),o=t[t.length-1]||"",i=/^\s+([A-Za-z_$][\w$]*(?:\.[A-Za-z_$][\w$]*)*)/.exec(n.slice(r+2));if(i&&/[\w$)\]"'`]/.test(o)&&!/\b(?:import|export|return|typeof|case|new|in|of)$/.test(t)){e+="instanceof __qmlas__("+i[1]+")",r+=1+i[0].length;continue}}e+=o}return e}function f(n){try{r.parse(n);return!0}catch{return!1}}function c(n,e){try{let e=function(n){n=u(n);try{return r.parse(n)}catch(e){if(!/Unterminated string/.test(e&&e.message))throw e;return r.parse(l(n))}}(n);return e.figure_out_scope(),e}catch(t){let r=t&&t.message?t.message:String(t);throw Error(e+": "+r+`
`+n)}}function p(n,e,s){let l=e.shadow||null;return i(o(n.transform(new r.TreeTransformer(n=>{if(e.typeMember&&n instanceof r.AST_Dot&&"string"==typeof n.property&&n.expression instanceof r.AST_SymbolRef&&n.expression.thedef&&n.expression.thedef.undeclared){let t=e.typeMember(n.expression.name,n.property)||e.qualifiedMember&&e.qualifiedMember(n.expression.name,n.property);if(t){if(s)s.add(n.expression.name);return a(t)}}},function(n){if(n instanceof r.AST_Binary&&n.operator==="instanceof"&&n.right instanceof r.AST_Call&&n.right.expression instanceof r.AST_SymbolRef&&n.right.expression.name==="__qmlas__")return new r.AST_Call({expression:a("JQ.as"),args:[n.left,n.right.args[0]]});if(n instanceof r.AST_SymbolRef&&n.name==="__qmlas__")return;if(n instanceof r.AST_SymbolRef&&n.thedef&&n.thedef.undeclared){let t=e(n.name);if(t==null)return;if(s)s.add(n.name);let r=a(t);if(l&&t===l.root)r.$qmlRoot=!0;if(n.name==="Qt")r.$qmlQt=!0;return r}if(l&&function(n,e){if(!(n instanceof r.AST_Dot||n instanceof r.AST_Sub)||!function(n,e){return!!n.$qmlRoot||e.selfIsRoot&&n instanceof r.AST_SymbolRef&&n.name==="$self"}(n.expression,e))return!1;let t=n instanceof r.AST_Dot?n.property:n.property instanceof r.AST_String?n.property.value:null;return t===null||e.names.has(t)}(n,l))return n.expression=new r.AST_Call({expression:a("JQ.sv"),args:[n.expression,a(l.cls)]}),n;if(n instanceof r.AST_UnaryPrefix&&n.operator==="typeof"&&n.expression instanceof r.AST_Call&&n.expression.expression instanceof r.AST_Dot&&n.expression.expression.property==="ctx"&&n.expression.expression.expression instanceof r.AST_SymbolRef&&n.expression.expression.expression.name==="JQ")return n.expression.expression.property="ctxValue",n;if(n instanceof r.AST_Call&&!n.optional&&!m(n.expression)){let e=function(n){let e=n.expression,t=e instanceof r.AST_Dot&&e.expression;return!t||e.property!=="connect"&&e.property!=="disconnect"||!(t instanceof r.AST_PropAccess)||t.expression instanceof r.AST_Super?null:new r.AST_Call({start:n.start,end:n.end,expression:a(e.property==="connect"?"JQ.connectTo":"JQ.disconnectFrom"),args:[t.expression,t instanceof r.AST_Dot?new r.AST_String({value:t.property}):t.property].concat(n.args)})}(n);if(e)return e}if(function(n,e){return!(n instanceof r.AST_Dot)||m(n)||n.expression instanceof r.AST_Super||!function(){if(!d)d=t(482).methodNames();return d}().has(n.property)?!1:n.expression instanceof r.AST_SymbolRef&&n.expression.name==="JQ"?!1:!e?!0:(e instanceof r.AST_Call||e instanceof r.AST_PropAccess)&&e.expression===n?!1:e instanceof r.AST_Template&&e.tag===n?!1:e instanceof r.AST_Assign&&e.left===n?!1:e instanceof r.AST_Unary&&(e.operator==="++"||e.operator==="--"||e.operator==="delete")?!1:e instanceof r.AST_ForEnumeration&&e.init===n?!1:e instanceof r.AST_DefaultValue&&e.name===n?!1:!(e instanceof r.AST_Destructured||e instanceof r.AST_DestructuredKeyVal)}(n,this.parent()))return _(n);if(e.isQmlMethod&&n instanceof r.AST_Call&&n.expression instanceof r.AST_Dot&&!n.optional&&!n.expression.optional&&e.isQmlMethod(function(n){return n instanceof r.AST_SymbolRef&&n.name==="$self"||n.$qmlSelf?"self":n instanceof r.AST_Sub&&n.expression instanceof r.AST_SymbolRef&&n.expression.name==="$s"&&n.property instanceof r.AST_Number?n.property.value:null}(n.expression.expression),n.expression.property))return n.expression.property=t(482).directName(n.expression.property),n;if(n instanceof r.AST_Call&&n.expression instanceof r.AST_Dot&&n.expression.property==="callLater"&&n.expression.expression.$qmlQt){let e=n.args[0];if((e instanceof r.AST_Dot||e instanceof r.AST_Sub)&&!m(e)&&!(e.expression instanceof r.AST_Super))n.args[0]=_(e)}if(e.callingContext&&n instanceof r.AST_Call&&n.expression instanceof r.AST_Dot&&n.expression.property==="createComponent")return new r.AST_Call({start:n.start,end:n.end,expression:a("JQ.callCreateComponent"),args:[n.expression.expression,a(e.callingContext().scope)].concat(n.args)});if(e.callingContext&&n instanceof r.AST_Call&&n.expression instanceof r.AST_Dot&&n.expression.property==="createQmlObject"){let t=e.callingContext();return new r.AST_Call({start:n.start,end:n.end,expression:a("JQ.callCreateQmlObject"),args:[n.expression.expression,a(t.qt),a(t.scope),a(t.ids)].concat(n.args)})}}))))}let d=null;function m(n){for(let e=n;e instanceof r.AST_PropAccess||e instanceof r.AST_Call;e=e.expression)if(e.optional)return!0;return!1}function _(n){let e=n instanceof r.AST_Dot?new r.AST_String({value:n.property}):n.property;return new r.AST_Call({start:n.start,end:n.end,expression:a("JQ.methodValue"),args:[n.expression,e]})}let h={beautify:!1,comments:!1,ascii_only:!1};function S(n){n=u(n);try{return r.parse("("+n+`
)`),n}catch(e){if(/Unterminated string/.test(e&&e.message))return S(l(n));let t=r.parse("(function(){return "+n+`
})`).body[0].body.body.filter(n=>!(n instanceof r.AST_EmptyStatement));return t.length===1&&t[0]instanceof r.AST_Return&&t[0].value?t[0].value.print_to_string(h):n}}function v(n,e){let t=[];return n.walk(new r.TreeWalker(function(o){if(o!==n&&o instanceof r.AST_Lambda)return!0;if(o instanceof r.AST_Call){let n=o.expression;if(n instanceof r.AST_SymbolRef&&e.has(n.name)&&(!n.thedef||n.thedef.undeclared)||n instanceof r.AST_Dot&&n.property==="wait")t.push(o)}})),t}function y(n,e){return c("("+n.replace(/^function\s+[\w$]+\s*\(/,"function(")+`
)`,e)}n.exports={rewriteValue:function(n,e,t,o,i){if(e&&!f("(function()"+u(n)+`
)`)&&f("("+u(n)+`
)`))e=!1;let s=e?"(function("+t+")"+n+`
)`:"(function("+t+"){return("+S(n)+`
)})`,a=new Set,l=c(s,i);if(e)!function(n){let e=n.body[0]&&n.body[0].body;if(!(e instanceof r.AST_Lambda))return;let t=n=>{let e=n.length-1;while(e>=0&&n[e]instanceof r.AST_EmptyStatement)e--;if(e<0)return;let o=n[e];if(o instanceof r.AST_SimpleStatement)n[e]=new r.AST_Return({value:o.body});else if(o instanceof r.AST_If)for(let n of["body","alternative"]){let e=o[n];if(e instanceof r.AST_BlockStatement)t(e.body);else if(e instanceof r.AST_SimpleStatement)o[n]=new r.AST_Return({value:e.body})}else if(o instanceof r.AST_BlockStatement)t(o.body)};t(e.body)}(l);return{code:p(l,o,a).print_to_string(h).replace(/;$/,""),free:a}},rewriteHandler:function(n,e,t,r,o,i){let s;return s=e==="function"?"(function("+t+",...$a){return("+n+`
).apply($self,$a)})`:e==="block"?"(function("+t+(r.length?",":"")+r.join(",")+"){"+n+`
})`:"(function("+t+(r.length?",":"")+r.join(",")+"){"+n+`
})`,p(c(s,i),o,null).print_to_string(h).replace(/;$/,"")},rewriteMethod:function(n,e,t,o,i=null){let s=y(n,o),a=s.body[0].body,l=i?new Set(v(a,i)):null;if(l&&l.size)a=(s=s.transform(new r.TreeTransformer(null,function(n){if(l.has(n))return new r.AST_Await({start:n.start,end:n.end,expression:n})}))).body[0].body;a.body.unshift(r.parse(e).body[0]),function(n,e){n.walk(new r.TreeWalker(function(t){if(t!==n&&t instanceof r.AST_Lambda&&!(t instanceof r.AST_Arrow))return!0;if(t instanceof r.AST_This){t.$qmlSelf=!0;if(e)t.$qmlRoot=!0}}))}(a,t.shadow&&t.shadow.selfIsRoot),s.figure_out_scope();let u=(s=p(s,t,null)).print_to_string(h).replace(/;$/,"");if(l&&l.size)u=u.replace(/^(\(?)function\(/,"$1async function(");return u},methodWaits:function(n,e,t){return v(y(n,t).body[0].body,e).length>0},expressionText:S}},523(n,e,t){let r=t(632),o=r.parse("JQ.forIn").body[0].body;n.exports={forIn:function(n){return n.transform(new r.TreeTransformer(null,function(n){if(!(n instanceof r.AST_ForIn)||n.object instanceof r.AST_Object||n.object instanceof r.AST_Array)return;return n.object=new r.AST_Call({start:n.object.start,end:n.object.end,expression:o.clone(!0),args:[n.object]}),n}))}}},302(n){class e{constructor(n,e=!1){this.parent=n,this.ids=new Map,this.slots=1,this.root=null,this.isDelegate=e,this.index=0}}class t{constructor(n,e,t,r){this.type=n,this.line=e,this.scope=t,this.parent=r,this.id=null,this.slot=-1,this.children=[],this.assigns=[],this.handlers=[],this.propdefs=[],this.aliases=[],this.signals=[],this.methods=[],this.enums=[],this.typeRef=null,this.className=null,this.index=0}hasMembers(){return this.propdefs.length||this.aliases.length||this.signals.length||this.methods.length||this.enums.length}}function r(n){return"string"==typeof n?n:Array.isArray(n)&&n[0]==="dot"?r(n[1])+"."+r(n[2]):Array.isArray(n)&&n[0]==="name"?n[1]:String(n)}function o(n){return n==null?"":String(n).trim().replace(/;+$/,"").trim()}function i(n,e){return n&&n.info?n.info.line+1:e}function s(n){return n&&n.info&&"number"==typeof n.info.col?n.info.col+1:0}function a(n){return n&&"number"==typeof n.line?{line:n.line+1,col:n.col+1}:null}function l(n){return n?a(n.info)||(Array.isArray(n[1])?a(n[1].info):null):null}function u(n){let e=n.slice(n.lastIndexOf(".")+1);return/^on[A-Z]/.test(e)}class f{constructor(n,e){this.name=n,this.fileName=e,this.imports=[],this.pragmas=[],this.root=null,this.scopes=[],this.elements=[],this.singleton=!1}reparentToScope(n,e){let t=n.scope,r=o=>{if(o.scope===t){o.scope=e;if(o.id)t.ids.delete(o.id),o.slot=o===n?0:e.slots++,e.ids.set(o.id,o.slot);else if(o===n)o.slot=0;for(let n of o.children)r(n)}};r(n),n.parent=null,e.root=n}newScope(n,t){let r=new e(n,t);return r.index=this.scopes.length,this.scopes.push(r),r}build(n){for(let e of n[1]||[]){let n=a(e.info)||{line:1,col:1};this.imports.push({path:e[1],version:e[2],as:e[3],isModule:e[4],line:n.line,col:n.col})}for(let e of n[3]||[])this.pragmas.push(e);this.singleton=this.pragmas.some(n=>JSON.stringify(n).indexOf("Singleton")>=0);let e=this.newScope(null,!1);return this.root=this.element(n[2],e,null),this}element(n,e,o){let a=new t(r(n[1]),i(n,o?o.line:1),e,o);a.col=s(n),a.onProp=n[2]||null,a.index=this.elements.length,this.elements.push(a);if(!e.root)e.root=a,a.slot=0;for(let t of n[3]||[])t&&this.member(a,t,e);return a}elementValue(n,e,t,r){if(r){let t=this.newScope(e,!0);return this.element(n,t,null)}return this.element(n,e,t)}member(n,e,t){let line=i(e,n.line),col=s(e);switch(e[0]){case"qmlprop":{let i=r(e[1]),s=e[2];if(i==="id"){n.id=s[1][1],n.idAt={line,col},n.idValueAt=l(s);if(t.ids.has(n.id)&&!t.duplicateId)t.duplicateId=n;if(n.slot!==0)n.slot=t.slots++;t.ids.set(n.id,n.slot);return}if(u(i)){n.handlers.push({name:i,value:s,raw:o(e[3]),line,col});return}let f=s&&s[0]==="stat"?s[1]:null;if(f&&f[0]==="qmlelem"){n.assigns.push({name:i,elementNode:f,line,col});return}if(f&&f[0]==="array"&&f[1].length&&f[1].every(n=>n[0]==="qmlelem")){n.assigns.push({name:i,elementNodes:f[1],line,col});return}let c=Array.isArray(e[1])?a(e[1].info):null;n.assigns.push({name:i,value:s,raw:o(e[3]),line,col,nameAt:c||{line,col},valueAt:l(s)});return}case"qmlobj":{let o=r(e[1]);for(let i of e[2]||[])i[0]!=="qmlprop"||this.member(n,["qmlprop",o+"."+r(i[1]),i[2],i[3]],t);return}case"qmlrequired":(n.requiredNames||(n.requiredNames=[])).push(e[1]);return;case"qmlpropdef":{let t=e[1]||[],r={name:e[2],type:e[3],defaultProp:!!t[0],required:!!t[1],readonly:!!t[2],line};r.nameAt=a(e.nameInfo)||{line,col},r.declAt=a(e.declInfo)||a(e.info)||{line,col};let i=e[4];r.valueAt=l(i);let s=i&&i[0]==="stat"?i[1]:null;if(s&&s[0]==="qmlelem")r.elementNode=s;else{if(s&&s[0]==="array"&&s[1].length&&s[1].every(n=>n[0]==="qmlelem")){n.propdefs.push(r),n.assigns.push({name:r.name,elementNodes:s[1],line,col});return}if(i)r.value=i,r.raw=o(e[5])}n.propdefs.push(r);return}case"qmlaliasdef":{let t=e.slice(2).filter(n=>"string"==typeof n&&n).flatMap(n=>n.split(".")),r=Array.isArray(e.info)?a(e.info[0]):null;n.aliases.push({name:e[1],path:t,line:r?r.line:n.line,refAt:r,nameAt:a(e.nameInfo)});return}case"qmlsignaldef":n.signals.push({name:e[1],args:(e[2]||[]).map(n=>n.name),nameAt:a(e.info)});return;case"qmlmethod":n.methods.push({name:e[1],raw:o(e[3]),line,nameAt:a(e.info)});return;case"qmldefaultprop":{let r=e[1];this.member(n,r,t);if(r[0]==="qmlaliasdef")n.defaultAlias=n.aliases[n.aliases.length-1];if(r[0]==="qmlpropdef")n.propdefs[n.propdefs.length-1].defaultProp=!0;return}case"qmlenumdef":n.enums.push({name:e[1],values:e[2]});return;case"qmlinlinecomponent":if(!n.inlineComponents)n.inlineComponents=[];n.inlineComponents.push({name:e[1],node:e[2],at:a(e.info)||{line,col}});return;case"qmlelem":{if(n.type==="Component"){n.componentBody=this.element(e,this.newScope(t,!0),null);return}let r=this.element(e,t,n);n.children.push(r);return}default:return}}}n.exports={FileModel:f,Element:t,Scope:e,inlineModel:function(n,e){let t=new f(e.name,n.fileName);return t.imports=n.imports,t.dir=n.dir,t.module="",t.url=n.url,t.inlineOf=n,t.usesScopedQt=n.usesScopedQt,t.createsQmlObjects=n.createsQmlObjects,t.documentImports=n.documentImports,t.root=t.element(e.node,t.newScope(null,!1),null),t}}},779(n){n.exports={selectVersion:function(n,e,t){let r=e===void 0?null:String(e).split(".").map(Number),o=null,i=null;for(let e of n){let n=t(e);if(n!==void 0)for(let t of Array.isArray(n)?n:[n]){let n=String(t).split(".").map(Number),s=n[0],a=n[1]||0;if(r&&(s!==r[0]||r.length>1&&a>r[1])||i&&(s<i[0]||s===i[0]&&a<i[1]))continue;o=e,i=[s,a]}}return o}}},940(n,e){var r,o,i=P(["break","case","catch","const","continue","debugger","default","delete","do","else","finally","for","function","if","in","of","instanceof","new","return","switch","throw","try","typeof","var","let","void","while","with"]);P(["abstract","boolean","byte","char","class","double","enum","export","extends","final","float","goto","implements","import","int","interface","long","native","package","private","protected","public","short","static","super","synchronized","throws","transient","volatile"]);var s=P(["return","new","delete","throw","else","case"]),a=P(["false","null","true","undefined"]),l=P(q("+-*&%=<>!?|~^")),u=/^0x[0-9a-f]+$/i,f=/^0[0-7]+$/,c=/^\d*\.?\d*(?:e[+-]?\d*(?:\d\.?|\.?\d)\d*)?$/i,p=P(["in","of","instanceof","typeof","new","void","delete","++","--","+","-","!","~","&","|","^","*","/","%",">>","<<",">>>","<",">","<=",">=","==","===","!=","!==","?","?.","??","**","**=","=","+=","-=","/=","*=","%=",">>=","<<=",">>>=","|=","^=","&=","&&","||","=>"]),d=!1,m=P(q(`  
\r\t\f\v​᠎             　\ufeff`)),_=P(q("[{(,.;:")),h=P(q("[]{}(),;:"));P(q("gmsiy"));var S={letter:RegExp("[\\u0041-\\u005A\\u0061-\\u007A\\u00AA\\u00B5\\u00BA\\u00C0-\\u00D6\\u00D8-\\u00F6\\u00F8-\\u02C1\\u02C6-\\u02D1\\u02E0-\\u02E4\\u02EC\\u02EE\\u0370-\\u0374\\u0376\\u0377\\u037A-\\u037D\\u0386\\u0388-\\u038A\\u038C\\u038E-\\u03A1\\u03A3-\\u03F5\\u03F7-\\u0481\\u048A-\\u0527\\u0531-\\u0556\\u0559\\u0561-\\u0587\\u05D0-\\u05EA\\u05F0-\\u05F2\\u0620-\\u064A\\u066E\\u066F\\u0671-\\u06D3\\u06D5\\u06E5\\u06E6\\u06EE\\u06EF\\u06FA-\\u06FC\\u06FF\\u0710\\u0712-\\u072F\\u074D-\\u07A5\\u07B1\\u07CA-\\u07EA\\u07F4\\u07F5\\u07FA\\u0800-\\u0815\\u081A\\u0824\\u0828\\u0840-\\u0858\\u08A0\\u08A2-\\u08AC\\u0904-\\u0939\\u093D\\u0950\\u0958-\\u0961\\u0971-\\u0977\\u0979-\\u097F\\u0985-\\u098C\\u098F\\u0990\\u0993-\\u09A8\\u09AA-\\u09B0\\u09B2\\u09B6-\\u09B9\\u09BD\\u09CE\\u09DC\\u09DD\\u09DF-\\u09E1\\u09F0\\u09F1\\u0A05-\\u0A0A\\u0A0F\\u0A10\\u0A13-\\u0A28\\u0A2A-\\u0A30\\u0A32\\u0A33\\u0A35\\u0A36\\u0A38\\u0A39\\u0A59-\\u0A5C\\u0A5E\\u0A72-\\u0A74\\u0A85-\\u0A8D\\u0A8F-\\u0A91\\u0A93-\\u0AA8\\u0AAA-\\u0AB0\\u0AB2\\u0AB3\\u0AB5-\\u0AB9\\u0ABD\\u0AD0\\u0AE0\\u0AE1\\u0B05-\\u0B0C\\u0B0F\\u0B10\\u0B13-\\u0B28\\u0B2A-\\u0B30\\u0B32\\u0B33\\u0B35-\\u0B39\\u0B3D\\u0B5C\\u0B5D\\u0B5F-\\u0B61\\u0B71\\u0B83\\u0B85-\\u0B8A\\u0B8E-\\u0B90\\u0B92-\\u0B95\\u0B99\\u0B9A\\u0B9C\\u0B9E\\u0B9F\\u0BA3\\u0BA4\\u0BA8-\\u0BAA\\u0BAE-\\u0BB9\\u0BD0\\u0C05-\\u0C0C\\u0C0E-\\u0C10\\u0C12-\\u0C28\\u0C2A-\\u0C33\\u0C35-\\u0C39\\u0C3D\\u0C58\\u0C59\\u0C60\\u0C61\\u0C85-\\u0C8C\\u0C8E-\\u0C90\\u0C92-\\u0CA8\\u0CAA-\\u0CB3\\u0CB5-\\u0CB9\\u0CBD\\u0CDE\\u0CE0\\u0CE1\\u0CF1\\u0CF2\\u0D05-\\u0D0C\\u0D0E-\\u0D10\\u0D12-\\u0D3A\\u0D3D\\u0D4E\\u0D60\\u0D61\\u0D7A-\\u0D7F\\u0D85-\\u0D96\\u0D9A-\\u0DB1\\u0DB3-\\u0DBB\\u0DBD\\u0DC0-\\u0DC6\\u0E01-\\u0E30\\u0E32\\u0E33\\u0E40-\\u0E46\\u0E81\\u0E82\\u0E84\\u0E87\\u0E88\\u0E8A\\u0E8D\\u0E94-\\u0E97\\u0E99-\\u0E9F\\u0EA1-\\u0EA3\\u0EA5\\u0EA7\\u0EAA\\u0EAB\\u0EAD-\\u0EB0\\u0EB2\\u0EB3\\u0EBD\\u0EC0-\\u0EC4\\u0EC6\\u0EDC-\\u0EDF\\u0F00\\u0F40-\\u0F47\\u0F49-\\u0F6C\\u0F88-\\u0F8C\\u1000-\\u102A\\u103F\\u1050-\\u1055\\u105A-\\u105D\\u1061\\u1065\\u1066\\u106E-\\u1070\\u1075-\\u1081\\u108E\\u10A0-\\u10C5\\u10C7\\u10CD\\u10D0-\\u10FA\\u10FC-\\u1248\\u124A-\\u124D\\u1250-\\u1256\\u1258\\u125A-\\u125D\\u1260-\\u1288\\u128A-\\u128D\\u1290-\\u12B0\\u12B2-\\u12B5\\u12B8-\\u12BE\\u12C0\\u12C2-\\u12C5\\u12C8-\\u12D6\\u12D8-\\u1310\\u1312-\\u1315\\u1318-\\u135A\\u1380-\\u138F\\u13A0-\\u13F4\\u1401-\\u166C\\u166F-\\u167F\\u1681-\\u169A\\u16A0-\\u16EA\\u16EE-\\u16F0\\u1700-\\u170C\\u170E-\\u1711\\u1720-\\u1731\\u1740-\\u1751\\u1760-\\u176C\\u176E-\\u1770\\u1780-\\u17B3\\u17D7\\u17DC\\u1820-\\u1877\\u1880-\\u18A8\\u18AA\\u18B0-\\u18F5\\u1900-\\u191C\\u1950-\\u196D\\u1970-\\u1974\\u1980-\\u19AB\\u19C1-\\u19C7\\u1A00-\\u1A16\\u1A20-\\u1A54\\u1AA7\\u1B05-\\u1B33\\u1B45-\\u1B4B\\u1B83-\\u1BA0\\u1BAE\\u1BAF\\u1BBA-\\u1BE5\\u1C00-\\u1C23\\u1C4D-\\u1C4F\\u1C5A-\\u1C7D\\u1CE9-\\u1CEC\\u1CEE-\\u1CF1\\u1CF5\\u1CF6\\u1D00-\\u1DBF\\u1E00-\\u1F15\\u1F18-\\u1F1D\\u1F20-\\u1F45\\u1F48-\\u1F4D\\u1F50-\\u1F57\\u1F59\\u1F5B\\u1F5D\\u1F5F-\\u1F7D\\u1F80-\\u1FB4\\u1FB6-\\u1FBC\\u1FBE\\u1FC2-\\u1FC4\\u1FC6-\\u1FCC\\u1FD0-\\u1FD3\\u1FD6-\\u1FDB\\u1FE0-\\u1FEC\\u1FF2-\\u1FF4\\u1FF6-\\u1FFC\\u2071\\u207F\\u2090-\\u209C\\u2102\\u2107\\u210A-\\u2113\\u2115\\u2119-\\u211D\\u2124\\u2126\\u2128\\u212A-\\u212D\\u212F-\\u2139\\u213C-\\u213F\\u2145-\\u2149\\u214E\\u2160-\\u2188\\u2C00-\\u2C2E\\u2C30-\\u2C5E\\u2C60-\\u2CE4\\u2CEB-\\u2CEE\\u2CF2\\u2CF3\\u2D00-\\u2D25\\u2D27\\u2D2D\\u2D30-\\u2D67\\u2D6F\\u2D80-\\u2D96\\u2DA0-\\u2DA6\\u2DA8-\\u2DAE\\u2DB0-\\u2DB6\\u2DB8-\\u2DBE\\u2DC0-\\u2DC6\\u2DC8-\\u2DCE\\u2DD0-\\u2DD6\\u2DD8-\\u2DDE\\u2E2F\\u3005-\\u3007\\u3021-\\u3029\\u3031-\\u3035\\u3038-\\u303C\\u3041-\\u3096\\u309D-\\u309F\\u30A1-\\u30FA\\u30FC-\\u30FF\\u3105-\\u312D\\u3131-\\u318E\\u31A0-\\u31BA\\u31F0-\\u31FF\\u3400-\\u4DB5\\u4E00-\\u9FCC\\uA000-\\uA48C\\uA4D0-\\uA4FD\\uA500-\\uA60C\\uA610-\\uA61F\\uA62A\\uA62B\\uA640-\\uA66E\\uA67F-\\uA697\\uA6A0-\\uA6EF\\uA717-\\uA71F\\uA722-\\uA788\\uA78B-\\uA78E\\uA790-\\uA793\\uA7A0-\\uA7AA\\uA7F8-\\uA801\\uA803-\\uA805\\uA807-\\uA80A\\uA80C-\\uA822\\uA840-\\uA873\\uA882-\\uA8B3\\uA8F2-\\uA8F7\\uA8FB\\uA90A-\\uA925\\uA930-\\uA946\\uA960-\\uA97C\\uA984-\\uA9B2\\uA9CF\\uAA00-\\uAA28\\uAA40-\\uAA42\\uAA44-\\uAA4B\\uAA60-\\uAA76\\uAA7A\\uAA80-\\uAAAF\\uAAB1\\uAAB5\\uAAB6\\uAAB9-\\uAABD\\uAAC0\\uAAC2\\uAADB-\\uAADD\\uAAE0-\\uAAEA\\uAAF2-\\uAAF4\\uAB01-\\uAB06\\uAB09-\\uAB0E\\uAB11-\\uAB16\\uAB20-\\uAB26\\uAB28-\\uAB2E\\uABC0-\\uABE2\\uAC00-\\uD7A3\\uD7B0-\\uD7C6\\uD7CB-\\uD7FB\\uF900-\\uFA6D\\uFA70-\\uFAD9\\uFB00-\\uFB06\\uFB13-\\uFB17\\uFB1D\\uFB1F-\\uFB28\\uFB2A-\\uFB36\\uFB38-\\uFB3C\\uFB3E\\uFB40\\uFB41\\uFB43\\uFB44\\uFB46-\\uFBB1\\uFBD3-\\uFD3D\\uFD50-\\uFD8F\\uFD92-\\uFDC7\\uFDF0-\\uFDFB\\uFE70-\\uFE74\\uFE76-\\uFEFC\\uFF21-\\uFF3A\\uFF41-\\uFF5A\\uFF66-\\uFFBE\\uFFC2-\\uFFC7\\uFFCA-\\uFFCF\\uFFD2-\\uFFD7\\uFFDA-\\uFFDC]"),combining_mark:RegExp("[\\u0300-\\u036F\\u0483-\\u0487\\u0591-\\u05BD\\u05BF\\u05C1\\u05C2\\u05C4\\u05C5\\u05C7\\u0610-\\u061A\\u064B-\\u065F\\u0670\\u06D6-\\u06DC\\u06DF-\\u06E4\\u06E7\\u06E8\\u06EA-\\u06ED\\u0711\\u0730-\\u074A\\u07A6-\\u07B0\\u07EB-\\u07F3\\u0816-\\u0819\\u081B-\\u0823\\u0825-\\u0827\\u0829-\\u082D\\u0859-\\u085B\\u08E4-\\u08FE\\u0900-\\u0903\\u093A-\\u093C\\u093E-\\u094F\\u0951-\\u0957\\u0962\\u0963\\u0981-\\u0983\\u09BC\\u09BE-\\u09C4\\u09C7\\u09C8\\u09CB-\\u09CD\\u09D7\\u09E2\\u09E3\\u0A01-\\u0A03\\u0A3C\\u0A3E-\\u0A42\\u0A47\\u0A48\\u0A4B-\\u0A4D\\u0A51\\u0A70\\u0A71\\u0A75\\u0A81-\\u0A83\\u0ABC\\u0ABE-\\u0AC5\\u0AC7-\\u0AC9\\u0ACB-\\u0ACD\\u0AE2\\u0AE3\\u0B01-\\u0B03\\u0B3C\\u0B3E-\\u0B44\\u0B47\\u0B48\\u0B4B-\\u0B4D\\u0B56\\u0B57\\u0B62\\u0B63\\u0B82\\u0BBE-\\u0BC2\\u0BC6-\\u0BC8\\u0BCA-\\u0BCD\\u0BD7\\u0C01-\\u0C03\\u0C3E-\\u0C44\\u0C46-\\u0C48\\u0C4A-\\u0C4D\\u0C55\\u0C56\\u0C62\\u0C63\\u0C82\\u0C83\\u0CBC\\u0CBE-\\u0CC4\\u0CC6-\\u0CC8\\u0CCA-\\u0CCD\\u0CD5\\u0CD6\\u0CE2\\u0CE3\\u0D02\\u0D03\\u0D3E-\\u0D44\\u0D46-\\u0D48\\u0D4A-\\u0D4D\\u0D57\\u0D62\\u0D63\\u0D82\\u0D83\\u0DCA\\u0DCF-\\u0DD4\\u0DD6\\u0DD8-\\u0DDF\\u0DF2\\u0DF3\\u0E31\\u0E34-\\u0E3A\\u0E47-\\u0E4E\\u0EB1\\u0EB4-\\u0EB9\\u0EBB\\u0EBC\\u0EC8-\\u0ECD\\u0F18\\u0F19\\u0F35\\u0F37\\u0F39\\u0F3E\\u0F3F\\u0F71-\\u0F84\\u0F86\\u0F87\\u0F8D-\\u0F97\\u0F99-\\u0FBC\\u0FC6\\u102B-\\u103E\\u1056-\\u1059\\u105E-\\u1060\\u1062-\\u1064\\u1067-\\u106D\\u1071-\\u1074\\u1082-\\u108D\\u108F\\u109A-\\u109D\\u135D-\\u135F\\u1712-\\u1714\\u1732-\\u1734\\u1752\\u1753\\u1772\\u1773\\u17B4-\\u17D3\\u17DD\\u180B-\\u180D\\u18A9\\u1920-\\u192B\\u1930-\\u193B\\u19B0-\\u19C0\\u19C8\\u19C9\\u1A17-\\u1A1B\\u1A55-\\u1A5E\\u1A60-\\u1A7C\\u1A7F\\u1B00-\\u1B04\\u1B34-\\u1B44\\u1B6B-\\u1B73\\u1B80-\\u1B82\\u1BA1-\\u1BAD\\u1BE6-\\u1BF3\\u1C24-\\u1C37\\u1CD0-\\u1CD2\\u1CD4-\\u1CE8\\u1CED\\u1CF2-\\u1CF4\\u1DC0-\\u1DE6\\u1DFC-\\u1DFF\\u20D0-\\u20DC\\u20E1\\u20E5-\\u20F0\\u2CEF-\\u2CF1\\u2D7F\\u2DE0-\\u2DFF\\u302A-\\u302F\\u3099\\u309A\\uA66F\\uA674-\\uA67D\\uA69F\\uA6F0\\uA6F1\\uA802\\uA806\\uA80B\\uA823-\\uA827\\uA880\\uA881\\uA8B4-\\uA8C4\\uA8E0-\\uA8F1\\uA926-\\uA92D\\uA947-\\uA953\\uA980-\\uA983\\uA9B3-\\uA9C0\\uAA29-\\uAA36\\uAA43\\uAA4C\\uAA4D\\uAA7B\\uAAB0\\uAAB2-\\uAAB4\\uAAB7\\uAAB8\\uAABE\\uAABF\\uAAC1\\uAAEB-\\uAAEF\\uAAF5\\uAAF6\\uABE3-\\uABEA\\uABEC\\uABED\\uFB1E\\uFE00-\\uFE0F\\uFE20-\\uFE26]"),connector_punctuation:RegExp("[\\u005F\\u203F\\u2040\\u2054\\uFE33\\uFE34\\uFE4D-\\uFE4F\\uFF3F]"),digit:RegExp("[\\u0030-\\u0039\\u0660-\\u0669\\u06F0-\\u06F9\\u07C0-\\u07C9\\u0966-\\u096F\\u09E6-\\u09EF\\u0A66-\\u0A6F\\u0AE6-\\u0AEF\\u0B66-\\u0B6F\\u0BE6-\\u0BEF\\u0C66-\\u0C6F\\u0CE6-\\u0CEF\\u0D66-\\u0D6F\\u0E50-\\u0E59\\u0ED0-\\u0ED9\\u0F20-\\u0F29\\u1040-\\u1049\\u1090-\\u1099\\u17E0-\\u17E9\\u1810-\\u1819\\u1946-\\u194F\\u19D0-\\u19D9\\u1A80-\\u1A89\\u1A90-\\u1A99\\u1B50-\\u1B59\\u1BB0-\\u1BB9\\u1C40-\\u1C49\\u1C50-\\u1C59\\uA620-\\uA629\\uA8D0-\\uA8D9\\uA900-\\uA909\\uA9D0-\\uA9D9\\uAA50-\\uAA59\\uABF0-\\uABF9\\uFF10-\\uFF19]")};function v(n){return S.letter.test(n)}function y(n){return(n=n.charCodeAt(0))>=48&&n<=57}function b(n){return n=="$"||n=="_"||v(n)}function A(n){return b(n)||S.combining_mark.test(n)||S.digit.test(n)||S.connector_punctuation.test(n)||n=="‌"||n=="‍"}function T(n,e,t,r){this.message=n,this.line=e+1,this.col=t+1,this.pos=r+1,this.stack=Error().stack}T.prototype.toString=function(){return this.message+" (line: "+this.line+", col: "+this.col+", pos: "+this.pos+")\n\n"+this.stack};function g(n,e,t,r){throw new T(n,e,t,r)}function w(n,e,t){return n.type==e&&(t==null||n.value==t)}var E={},k=P(["typeof","void","delete","--","++","!","~","-","+"]),x=P(["--","++"]),D=function(n,e,t){while(t<n.length)e[n[t]]=n[t].substr(0,n[t].length-1),t++;return e}(["+=","-=","/=","*=","%=",">>=","<<=",">>>=","|=","^=","&=","**="],{"=":!0},0),N=function(n,e){for(var t=0,r=1;t<n.length;++t,++r){var o=n[t];for(var i=0;i<o.length;++i)e[o[i]]=r}return e}([["??"],["||"],["&&"],["|"],["^"],["&"],["==","===","!=","!=="],["<",">","<=",">=","in","instanceof"],[">>","<<",">>>"],["+","-"],["*","/","%"],["**"]],{}),O=P(["for","do","while","switch"]),R=P(["atom","num","string","regexp","name"]);function I(n,e,t){this.name=n,this.start=e,this.end=t}I.prototype.toString=function(){return this.name};function C(n){var e=$(arguments,1);return function(){return n.apply(this,e.concat($(arguments)))}}function F(n){if(n instanceof Function)n=n();for(var e=1,t=arguments.length;--t>0;++e)arguments[e]();return n}function P(n){var e={};for(var t=0;t<n.length;++t)e[n[t]]=!0;return e}function $(n,e){return Array.prototype.slice.call(n,e||0)}function q(n){return n.split("")}function L(n,e){return Object.prototype.hasOwnProperty.call(n,e)}var M=function(){};e.parse=r;function B(n,e,t,r,o){T.call(this,n,e,t,r);var i=function(n,e){var t="",r=n.split(`
`);for(var o=e-3;o<=e+3;o++)if(o>=0&&o<r.length)t+=(o===e?">>":"  ")+(o+1)+"  "+r[o]+`
`;return t}(o,e);this.comment=i||"",this.message+=" (line: "+this.line+", col: "+t+", pos: "+r+")\n"+i+`
`,this.file=U.nowParsingFile}B.prototype=Error();function U(n,e,t){e=e||U.QMLDocument;var r=(n=function(n){if(n.indexOf(":")<0)return n;var e="[A-Za-z_$][\\w$]*(?:\\.[A-Za-z_$][\\w$]*)*(?:\\s*<[^<>()]*>)?",t=function(n){return n.replace(/[^\n]/g," ")},r=function(n){return n.replace(RegExp("([A-Za-z_$][\\w$]*\\s*)(:\\s*"+e+")","g"),function(n,e,r){return e+t(r)})};return n=n.replace(RegExp("(\\bfunction\\b\\s*[A-Za-z_$]?[\\w$]*\\s*\\()([^()]*)(\\))(\\s*:\\s*"+e+")?","g"),function(n,e,o,i,s){return e+r(o)+i+(s?t(s):"")}),n=n.replace(RegExp("\\(([^()]*:[^()]*)\\)(\\s*:\\s*"+e+")?(\\s*=>)","g"),function(n,e,o,i){return"("+r(e)+")"+(o?t(o):"")+i})}(String(n))).replace(/\r\n?|[\n\u2028\u2029]/g,`
`).replace(/^\uFEFF/,""),S={input:"string"==typeof(n=function(n,e){D=function(n){throw new B(n,t.tokline,t.tokcol,t.tokpos,t.text)};if(e===U.QMLDocument)I=function(){return V("Unterminated string constant",function(){for(var n=o(),e="";;){var t=o(!0);if(t=="\\")t=O(!0);else if(t==n)break;e+=t}return T("string",e)})};var t={text:n.replace(/\r\n?|[\n\u2028\u2029]/g,`
`).replace(/^\uFEFF/,""),pos:0,tokpos:0,line:0,tokline:0,col:0,tokcol:0,newline_before:!1,regex_allowed:!1,comments_before:[]};function r(){return t.text.charAt(t.pos)}function o(n,e){var r=t.text.charAt(t.pos++);if(n&&!r)throw E;return r==`
`?(t.newline_before=t.newline_before||!e,++t.line,t.col=0):++t.col,r}function d(n,e){var r=t.text.indexOf(n,t.pos);if(e&&r==-1)throw E;return r}function S(){t.tokline=t.line,t.tokcol=t.col,t.tokpos=t.pos}function T(n,e,r){t.regex_allowed=n=="operator"&&!L(x,e)||n=="keyword"&&L(s,e)||n=="punc"&&L(_,e);var o={type:n,value:e,line:t.tokline,col:t.tokcol,pos:t.tokpos,endpos:t.pos,nlb:t.newline_before};if(!r){o.comments_before=t.comments_before,t.comments_before=[];for(var i=0,a=o.comments_before.length;i<a;i++)o.nlb=o.nlb||o.comments_before[i].nlb}return t.newline_before=!1,o}function w(){while(L(m,r()))o()}function k(n){var e="",t=r(),i=0;while(t&&n(t,i++))e+=o(),t=r();return e}function D(n){g(n,t.tokline,t.tokcol,t.tokpos)}function N(n){var e=!1,t=!1,r=!1,o=n==".",i=k(function(i,s){if(i=="x"||i=="X")return r?!1:r=!0;if(!r&&(i=="E"||i=="e"))return e?!1:e=t=!0;if(i=="-")return!!(t||s==0&&!n);if(i=="+")return t;return t=!1,i=="."?!o&&!r&&!e?o=!0:!1:y(i)||v(i)});if(n)i=n+i;var s=function(n){if(u.test(n))return parseInt(n.substr(2),16);if(f.test(n))return parseInt(n.substr(1),8);if(c.test(n))return parseFloat(n)}(i);if(!isNaN(s))return T("num",s);D("Invalid syntax: "+i)}function O(n){var e=o(!0,n);switch(e){case"n":return`
`;case"r":return"\r";case"t":return"\t";case"b":return"\b";case"v":return"\v";case"f":return"\f";case"0":return"\0";case"x":return String.fromCharCode(R(2));case"u":return String.fromCharCode(R(4));case`
`:return"";default:return e}}function R(n){for(var e=0;n>0;--n){var t=parseInt(o(!0),16);if(isNaN(t))D("Invalid hex-character pattern in string");e=e<<4|t}return e}function I(){return V("Unterminated string constant",function(){for(var n=o(),e="";;){var t=o(!0);if(t=="\\"){var r=0,i=null;t=k(function(n){if(n>="0"&&n<="7"){if(!i)return i=n,++r;if(i<="3"&&r<=2||i>="4"&&r<=1)return++r}return!1}),t=r>0?String.fromCharCode(parseInt(t,8)):O(!0)}else{if(t==n)break;if(t==`
`)throw E}e+=t}return T("string",e)})}function C(){o();var n=d(`
`),e;return n==-1?(e=t.text.substr(t.pos),t.pos=t.text.length):(e=t.text.substring(t.pos,n),t.pos=n),T("comment1",e,!0)}function F(){return o(),V("Unterminated multiline comment",function(){var n=d("*/",!0),e=t.text.substring(t.pos,n);t.pos=n+2,t.line+=e.split(`
`).length-1,t.newline_before=t.newline_before||e.indexOf(`
`)>=0;if(/^@cc_on/i.test(e))M("WARNING: at line "+t.line),M('*** Found "conditional comment": '+e),M("*** UglifyJS DISCARDS ALL COMMENTS.  This means your code might no longer work properly in Internet Explorer.");return T("comment2",e,!0)})}function P(){var n=!1,e="",t,s=!1,a;while((t=r())!=null)if(n){if(t!="u")D("Expecting UnicodeEscapeSequence -- uXXXX");if(!A(t=O()))D("Unicode char: "+t.charCodeAt(0)+" is not valid in identifier");e+=t,n=!1}else if(t=="\\")s=n=!0,o();else if(A(t))e+=o();else break;if(L(i,e)&&s)a=e.charCodeAt(0).toString(16).toUpperCase(),e="\\u"+"0000".substr(a.length)+a+e.slice(1);return e}function $(n){return V("Unterminated regular expression",function(){var e=!1,t,r=!1;while(t=o(!0))if(e)n+="\\"+t,e=!1;else if(t=="[")r=!0,n+=t;else if(t=="]"&&r)r=!1,n+=t;else{if(t=="/"&&!r)break;t=="\\"?e=!0:n+=t}var i=P();return T("regexp",[n,i])})}function q(n){function e(n){if(!r())return n;var t=n+r();return L(p,t)?(o(),e(t)):n}return T("operator",e(n||o()))}function H(){o();var n=t.regex_allowed;switch(r()){case"/":t.comments_before.push(C()),t.regex_allowed=n;return J();case"*":t.comments_before.push(F()),t.regex_allowed=n;return J()}return t.regex_allowed?$(""):q("/")}function j(){return o(),r()=="."&&t.text.charAt(t.pos+1)=="."?(o(),o(),T("punc","...")):y(r())?N("."):T("punc",".")}function V(n,e){try{return e()}catch(e){if(e===E)D(n);else throw e}}function J(n){if(n!=null)return $(n);w(),S();var e=r();if(!e)return T("eof");if(y(e))return N();if(e=='"'||e=="'"||e=="`")return I();if(L(h,e))return T("punc",o());if(e==".")return j();if(e=="/")return H();if(L(l,e))return q();if(e=="\\"||b(e))return(n=>L(i,n)?L(p,n)?T("operator",n):L(a,n)?T("atom",n):T("keyword",n):T("name",n))(P());D("Unexpected character '"+e+"'")}return J.context=function(n){if(n)t=n;return t},J}(n,e))?o(n,!0):n,token:null,prev:null,peeked:null,in_function:0,in_directives:!0,in_loop:0,labels:[]};S.token=j();function q(n,e){return w(S.token,n,e)}function H(){return S.peeked||(S.peeked=S.input())}function j(){return S.prev=S.token,S.peeked?(S.token=S.peeked,S.peeked=null):S.token=S.input(),S.in_directives=S.in_directives&&(S.token.type=="string"||q("punc",";")),S.token}function V(n,e,t,r){var o=S.input.context();g(n,e??o.tokline,t??o.tokcol,r??o.tokpos)}function J(n,e){V(e,n.line,n.col)}function Q(n){n??(n=S.token),J(n,"Unexpected token: "+n.type+" ("+n.value+")")}function Y(n,e){if(q(n,e))return j();J(S.token,"Unexpected token "+S.token.type+", expected "+n)}function W(n){return Y("punc",n)}function G(){return!t&&(S.token.nlb||q("eof")||q("punc","}")||S.token===S.qmlblock_end)}function z(){if(q("punc",";"))j();else if(!G())Q()}function X(n,...e){return e.info=n,e}function K(){W("(");var n=gn();return W(")"),n}function Z(n){return n}var nn=Z(function(){if(q("operator","/")||q("operator","/="))S.peeked=null,S.token=S.input(S.token.value.substr(1));switch(S.token.type){case"string":var n=S.in_directives,e=en();if(n&&e[1][0]=="string"&&!q("punc",","))return X(void 0,"directive",e[1][1]);return e;case"num":case"regexp":case"operator":case"atom":return en();case"name":return w(H(),"punc",":")?function(n){S.labels.push(n);var e=S.token,r=nn();if(t&&!L(O,r[0]))Q(e);return S.labels.pop(),X(void 0,"label",n,r)}(F(S.token.value,j,j)):en();case"punc":switch(S.token.value){case"{":return X(void 0,"block",on());case"[":case"(":return en();case";":j();return X(void 0,"block");default:Q()}case"keyword":switch(F(S.token.value,j)){case"break":return tn("break");case"continue":return tn("continue");case"debugger":z();return X(void 0,"debugger");case"do":return function(n){return Y("keyword","while"),X(void 0,"do",F(K,z),n)}(wn(nn));case"for":return function(){W("(");var n=null;if(!q("punc",";")){n=q("keyword","var")?(j(),ln(!0)):q("keyword","let")?(j(),un(!0)):gn(!0,!0);if(q("operator","in")){if(n&&(n[0]=="var"||n[0]=="let")&&n[1].length>1)V("Only one variable declaration allowed in for..in loop");return function(n){var e=n&&(n[0]=="var"||n[0]=="let")?X(void 0,"name",n[1][0]):n;j();var t=gn();return W(")"),X(void 0,"for-in",n,e,t,wn(nn))}(n)}if(q("operator","of")){if(n&&(n[0]=="var"||n[0]=="let")&&n[1].length>1)V("Only one variable declaration allowed in for..of loop");return function(n){var e=n&&(n[0]=="var"||n[0]=="let")?X(void 0,"name",n[1][0]):n;j();var t=gn();return W(")"),X(void 0,"for-of",n,e,t,wn(nn))}(n)}}return function(n){W(";");var e=q("punc",";")?null:gn();W(";");var t=q("punc",")")?null:gn();return W(")"),X(void 0,"for",n,e,t,wn(nn))}(n)}();case"function":return rn(!0);case"if":return function(){var n=K(),e=nn(),t;if(q("keyword","else"))j(),t=nn();return X(void 0,"if",n,e,t)}();case"return":if(S.in_function==0)V("'return' outside of function");return X(void 0,"return",q("punc",";")?(j(),null):G()?null:F(gn,z));case"switch":return X(void 0,"switch",K(),sn());case"throw":if(S.token.nlb)V("Illegal newline after 'throw'");return X(void 0,"throw",F(gn,z));case"try":return function(){var n=on(),e,t;if(q("keyword","catch")){j(),W("(");if(!q("name"))V("Name expected");var r=S.token.value;j(),W(")"),e=[r,on()]}if(q("keyword","finally"))j(),t=on();if(!e&&!t)V("Missing catch/finally blocks");return X(void 0,"try",n,e,t)}();case"var":return F(ln,z);case"let":return F(un,z);case"const":return F(fn,z);case"while":return X(void 0,"while",K(),wn(nn));case"with":return X(void 0,"with",K(),nn());default:Q()}}});function en(){return X(S.token,"stat",F(gn,z))}function tn(n){var e;if(!G())e=q("name")?S.token.value:null;if(e!=null){j();if(!function(n,e){for(var t=e.length;--t>=0;)if(e[t]==n)return!0;return!1}(e,S.labels))V("Label "+e+" without matching loop or statement")}else if(S.in_loop==0)V(n+" not inside a loop or switch");return z(),X(void 0,n,e)}var rn=function(n){var e=S.token,r=q("name")?F(S.token.value,j):null;if(n&&!r)Q();return W("("),X(e,n?"defun":"function",r,function(n,e){while(!q("punc",")")){n?n=!1:W(",");if(!t&&q("punc",")"))break;var r=q("punc","...");if(r)j();if(q("punc","{")||q("punc","[")){var o=0;do{if(q("punc","{")||q("punc","[")||q("punc","("))o++;else if(q("punc","}")||q("punc","]")||q("punc",")"))o--;if(q("eof"))Q();j()}while(o>0);e.push("$pattern")}else{if(!q("name"))Q();e.push((r?"...":"")+S.token.value),j()}if(!r&&q("operator","="))j(),gn(!1)}return j(),e}(!0,[]),function(){++S.in_function;var n=S.in_loop;S.in_directives=!0,S.in_loop=0;var e=on();return--S.in_function,S.in_loop=n,e}())};function on(){W("{");var n=[];while(!q("punc","}")){if(q("eof"))Q();n.push(nn())}return j(),n}var sn=C(wn,function(){W("{");var n=[],e=null;while(!q("punc","}")){if(q("eof"))Q();if(q("keyword","case"))j(),e=[],n.push([gn(),e]),W(":");else if(q("keyword","default"))j(),W(":"),e=[],n.push([null,e]);else{if(!e)Q();e.push(nn())}}return j(),n});function an(n){for(var e=[];;){if(!q("name"))Q();var t=S.token.value;j(),q("operator","=")?(j(),e.push([t,gn(!1,n)])):e.push([t]);if(!q("punc",","))break;j()}return e}function ln(n){return X(void 0,"var",an(n))}function un(n){return X(void 0,"let",an(n))}function fn(){return X(void 0,"const",an())}var cn=Z(function(n){if(q("operator","new"))return j(),function(){var n=cn(!1),e;return q("punc","(")?(j(),e=pn(")")):e=[],hn(X(void 0,"new",n,e),!0)}();if(q("punc","..."))return j(),X(void 0,"spread",gn(!1));if(q("punc")){switch(S.token.value){case"(":j();if(q("punc",")")){j();if(q("operator","=>"))return j(),hn(En([]),n);Q()}var e=gn();W(")");if(q("operator","=>"))return j(),hn(En(function(n){function e(n){return n[0]==="name"?[n[1]]:n[0]==="seq"?e(n[1]).concat(e(n[2])):n[0]==="assign"&&n[2]&&n[2][0]==="name"?[n[2][1]]:n[0]==="spread"?e(n[1]).map(function(n){return"..."+n}):n[0]==="object"||n[0]==="array"?["$pattern"]:[]}return e(n)}(e)),n);return hn(e,n);case"[":j();return hn(dn(),n);case"{":j();return hn(function(){var n=!0,e=[];while(!q("punc","}")){n?n=!1:W(",");if(!t&&q("punc","}"))break;if(q("punc","[")){j();var r=gn(!1);W("]"),q("punc","(")?e.push(["[]",rn(!1)]):(W(":"),e.push(["[]",gn(!1),r]));continue}var o=S.token.type,i=mn();o=="name"&&(i=="get"||i=="set")&&!q("punc",":")&&!q("punc",",")&&!q("punc","}")&&!q("punc","(")?e.push([_n(),rn(!1),i]):q("punc","(")?e.push([i,rn(!1)]):o=="name"&&(q("punc",",")||q("punc","}"))?e.push([i,X(void 0,"name",i)]):(W(":"),e.push([i,gn(!1)]))}return j(),X(void 0,"object",e)}(),n)}Q()}if(q("keyword","function"))return j(),hn(rn(!1),n);if(L(R,S.token.type))return hn(F(S.token.type=="regexp"?X(void 0,"regexp",S.token.value[0],S.token.value[1]):X(S.token,S.token.type,S.token.value),j),n);Q()});function pn(n,e,t){var r=!0,o=[];while(!q("punc",n)){r?r=!1:W(",");if(e&&q("punc",n))break;q("punc",",")&&t?o.push(["atom","undefined"]):o.push(gn(!1))}return j(),o}function dn(){return X(void 0,"array",pn("]",!t,!0))}function mn(){switch(S.token.type){case"num":case"string":return F(S.token.value,j)}return _n()}function _n(){switch(S.token.type){case"name":case"operator":case"keyword":case"atom":return F(S.token.value,j);default:Q()}}function hn(n,e){if(q("operator","?."))return j(),q("punc","[")?(j(),hn(X(void 0,"sub",n,F(gn,C(W,"]")),!0),e)):e&&q("punc","(")?(j(),hn(X(void 0,"call",n,pn(")"),!0),!0)):hn(X(S.token,"dot",n,_n(),!0),e);return q("punc",".")?(j(),hn(X(S.token,"dot",n,_n()),e)):q("punc","[")?(j(),hn(X(void 0,"sub",n,F(gn,C(W,"]"))),e)):e&&q("punc","(")?(j(),hn(X(void 0,"call",n,pn(")")),!0)):n}function Sn(n){while(n&&(n[0]==="dot"||n[0]==="sub"||n[0]==="call")){if(n[3]===!0)return!0;n=n[1]}return!1}function vn(n){if(q("operator")&&L(k,S.token.value))return yn("unary-prefix",F(S.token.value,j),vn(n));for(var e=cn(n);q("operator")&&L(x,S.token.value)&&!S.token.nlb;)e=yn("unary-postfix",S.token.value,e),j();return e}function yn(n,e,t){if((e=="++"||e=="--")&&!An(t))V("Invalid use of "+e+" operator");return X(void 0,n,e,t)}function bn(n,e,t){if(q("name","as")&&N.instanceof>e){j();var r=S.token.value;Y("name");while(q("punc","."))j(),r+="."+S.token.value,Y("name");return bn(X(void 0,"binary","instanceof",n,X(void 0,"name",r)),e,t)}var o=q("operator")?S.token.value:null;if(o&&o=="in"&&t)o=null;var i=o!=null?N[o]:null;if(i!=null&&i>e){j();var s=bn(vn(!0),i,t);return bn(X(void 0,"binary",o,n,s),e,t)}return n}function An(n){if(Sn(n))return!1;if(!t)return!0;switch(n[0]+""){case"dot":case"sub":case"new":case"call":return!0;case"name":return n[1]!="this"}}function Tn(n){var e=function(n){S.token;var e=bn(vn(!0),0,n);if(q("operator","?")){j();var t=gn(!1);return W(":"),X(void 0,"conditional",e,t,gn(!1,n))}return e}(n),t=S.token.value;if(e[0]==="name"&&q("operator","=>"))return j(),En([e[1]]);if(q("operator")&&L(D,t)){if(An(e))return j(),X(void 0,"assign",D[t],e,Tn(n));V("Invalid assignment")}return e}var gn=Z(function(n,e){if(arguments.length==0)n=!0;var t=Tn(e);return n&&q("punc",",")?(j(),X(void 0,"seq",t,gn(!0,e))):t});function wn(n){try{return++S.in_loop,n()}finally{--S.in_loop}}function En(n){var e=S.token,t;return t=q("punc","{")?on():[X(e,"stat",gn(!1))],X(e,"arrow",n,t)}V=function(n,e,t,o){var i=S.input.context();throw new B(n,e??i.tokline,t??i.tokcol,o??i.tokpos,r)},Y=function(n,e){if(q(n,e))return j();J(S.token,"Unexpected token "+S.token.type+" "+S.token.value+", expected "+n+" "+e)};var kn=nn;nn=function(){var n=!!nn.in_qmlprop;nn.in_qmlprop=!1;switch(S.token.type){case"punc":if(S.token.value===".")return w(H(),"name","pragma")?function(){j(),j();var n=S.token.value;return j(),In(),X(void 0,"qmlpragma",n)}():Q();case"keyword":if(S.token.value==="function")if(n)return j(),rn(!1)}return kn()},dn=function(){var n=S.token.pos,e=pn("]",!t,!0),o=S.token.pos;return X(void 0,"array",e,"["+r.substr(n,o-n))},gn=function(n,e){if(arguments.length==0)n=!0;var t=function(n){var e=S.token,t=Tn(n);if(q("punc","{")){if(Sn(t))Q();return X(e,"qmlelem",t[0]==="dot"?["dot",t[1][1],t[2]]:t[1],void 0,Nn())}return t}(e);return n&&q("punc",",")?(j(),X(void 0,"seq",t,gn(!0,e))):t};function xn(n,...e){var t=$(e);S.in_function++;var o=S.token.pos;if(q("punc","{")){var i={input:Object.assign({},S.input.context()),token:S.token,prev:S.prev,peeked:S.peeked};try{t.push(nn())}catch(n){if(!n||n.line===void 0)throw n;S.input.context(i.input),S.token=i.token,S.prev=i.prev,S.peeked=i.peeked,t.push(en())}}else t.push(nn());var s=S.token.pos;return S.in_function--,t.push(r.substr(o,s-o)),t.info=n,t}function Dn(n){return"string"==typeof n?n[0].toUpperCase()===n[0]:Dn(n[1])&&n[2][0].toUpperCase()===n[2][0]}function Nn(){W("{");var n=[];while(!q("punc","}")){if(q("eof"))Q();n.push(Rn())}return W("}"),S.qmlblock_end=S.token,d=!1,n}function On(n){var e=S.token,t=S.token.value,r;j();while(q("punc",".")&&w(H(),"name"))j(),t+="."+S.token.value,j();if(q("operator","<"))j(),r=S.token.value,j(),Y("operator",">"),t+="<"+r+">";if(!q("name"))J(S.token,"Expected token `identifier'");var o=S.token,i=S.token.value;j();function s(n){return n.nameInfo=o,n}if(t=="alias"){W(":");if(!q("name"))Q();var a=S.token.value;e=[S.token],j();var l=[];while(q("punc",".")){j();if(!q("name"))Q();e.push(S.token),l.push(S.token.value),j()}return s(X(e,"qmlaliasdef",i,a,l.join(".")))}if(q("punc",":"))return j(),nn.in_qmlprop=!0,s(xn(e,"qmlpropdef",n,i,t));if(q("punc",";"))j();return s(X(e,"qmlpropdef",n,i,t))}function Rn(){var n=S.token;if(q("keyword","function")){var e=S.token.pos;j();var t=S.token,o=rn(!0),i=S.token.pos;return X(t,"qmlmethod",o[1],o,r.substr(e,i-e))}if(q("name","signal"))return j(),q("punc",":")?(j(),xn(n,"qmlprop","signal")):function(){var n=S.token,e=S.token.value;j();var t=[];if(q("punc","(")){j();for(var r=!0;!q("punc",")");){r?r=!1:W(",");if(!q("name")&&!q("keyword","var"))Q();var o=S.token.value;j();if(q("punc",":")){j();if(!q("name")&&!q("keyword","var"))Q();var i=S.token.value;j(),t.push({type:i,name:o})}else{if(!q("name"))Q();t.push({type:o,name:S.token.value}),j()}}j()}if(q("punc",";"))j();return X(n,"qmlsignaldef",e,t)}();if(S.token.type=="name"){if(S.token.value=="enum")return j(),function(){var n=S.token.value;j();if(q("punc","{")){j();var e={},t=0;while(!q("punc","}")){var r=S.token.value;j();if(q("operator","=")){j();var o=q("operator","-");if(o)j();t=o?-S.token.value:S.token.value,j()}e[r]=t++,q("punc",",")&&j()}return j(),X(void 0,"qmlenumdef",n,e)}return X(void 0,"qmlenumdef",n,{})}();if(S.token.value=="component"&&w(H(),"name")){j();var s=S.token.value;return j(),W(":"),X(n,"qmlinlinecomponent",s,Rn())}var a=[!1,!1,!1];while((S.token.value=="default"||S.token.value=="required"||S.token.value=="readonly")&&!w(H(),"punc",":"))switch(S.token.value){case"default":a[0]=!0,j();break;case"required":a[1]=!0,j();break;case"readonly":a[2]=!0,j()}if(a[1]&&!a[0]&&!a[2]&&q("name")&&S.token.value!="property"){var l=S.token.value;j();if(q("punc",";"))j();return X(n,"qmlrequired",l)}if(S.token.value=="property"&&!w(H(),"punc",":")){j();var u=On(a);return u.declInfo=n,u}var f=hn(_n(),!1);if(d)return W(":"),nn.in_qmlprop=!0,xn(n,"qmlprop",f);if(f==="ListElement")d=!0;if(Dn(f)){var c;if(q("name","on")){j(),c=S.token.value,j();while(q("punc","."))j(),c+="."+S.token.value,j()}return X(n,"qmlelem",f,c,Nn())}if(q("punc","{"))return X(void 0,"qmlobj",f,Nn());return W(":"),nn.in_qmlprop=!0,xn(n,"qmlprop",f)}if(q("keyword","default"))return function(){var n=S.token;j(),Y("name","property");var e=On();return e.declInfo=n,X(void 0,"qmldefaultprop",e)}();j()}function In(){if(q("punc",":")){j();if(q("name")||q("keyword")||q("string")||q("atom")||q("num"))j()}}function Cn(){j();var n=S.token,e=S.token.value;return j(),In(),X(n,"qmlpragma",e)}function Fn(){var n=S.token;j();var e=S.token.value,t=S.token.type=="name";j();while(q("punc","."))j(),e+="."+S.token.value,j();if(q("num")){var o=r.slice(S.token.pos,S.token.endpos);j()}var i="";if(q("name","as"))j(),i=S.token.value,j();if(q("punc",";"))j();return X(n,"qmlimport",e,o,i,t)}return e===U.JSResource?function(){var n=[];while(!q("eof"))n.push(nn());return X(void 0,"jsresource",n)}():function(){for(var n=[],e=[];;)if(q("name","import"))n.push(Fn());else if(q("name","pragma"))e.push(Cn());else break;var t=Rn();if(!q("eof"))Q();return e.length>0?X(void 0,"toplevel",n,t,e):X(void 0,"toplevel",n,t)}()}U.nowParsingFile="",U.QMLDocument=1,U.JSResource=2,n.exports.parse=U},219(n,e,t){let r=t(940),{selectVersion:o}=t(779),{FileModel:i,Scope:s,Element:a}=t(302),{Codegen:l,TypeRef:u}=t(70),{checkFile:f}=t(874),c=t(482),{qtModule:p,transitiveModules:d,IMPORTED_TYPES:m}=t(904);function _(n){let e=[];for(let t of n.split("/"))if(t==="..")e.pop();else if(t&&t!==".")e.push(t);return e.join("/")}class h extends l{constructor(n,e){let t=new Map([[n.url,n]]);t.$modules=new Map,t.$document=!0,n.$env=e,n.$errors=[],super(t,n),this.env=e,this.refs=[],this.refByType=new Map}get errors(){return this.entry.$errors}report(n,e,t,r,o,i){this.entry.$errors.push({phase:e,line:t?t.line:0,col:t?t.col:0,message:r,follow:i})}resolveImports(n){let e=n.$env;n.typeImports=[],n.namespaces=new Map;for(let t of n.imports){let r=String(t.path||"").replace(/^["']|["']$/g,""),o=null;if(t.isModule)p(r)?o={qt:r}:Object.prototype.hasOwnProperty.call(e.modules,r)?o={module:r,version:t.version}:n.$errors.push({phase:0,line:t.line||1,col:t.col||1,message:'module "'+r+'" is not installed'});else if(r.endsWith(".js")){let o=_((n.dir?n.dir+"/":"")+r);if(Object.prototype.hasOwnProperty.call(e.scripts,o)){if(t.as)n.scriptImports.set(t.as,"JQ.scripts["+JSON.stringify(o)+"]")}else n.$errors.push({phase:0,line:t.line,col:t.col,message:"Script "+r+" unavailable"});continue}else{let i=_((n.dir?n.dir+"/":"")+r);if(i&&!Object.keys(e.files).some(n=>n.startsWith(i+"/")))n.$errors.push({phase:0,line:t.line,col:t.col,message:'"'+r+'": no such directory'});o={dir:i}}if(t.as){let e=n.namespaces.get(t.as);if(o&&e)o.alternatives=[e].concat(e.alternatives||[]);n.namespaces.set(t.as,o)}else if(o)n.typeImports.unshift(o)}n.eagerScripts=[...new Set(n.scriptImports.values())];for(let t of n.imports){let r=String(t.path||"");if(t.isModule&&Object.prototype.hasOwnProperty.call(e.modules,r))n.eagerScripts.push("JQ.moduleScripts["+JSON.stringify(r)+"]||[]")}}importedType(n,e){if(n.qt){let t=p(n.qt);return t.types.has(e)&&this.types.get(e==="ListElement"?"QtObject":t.key(e))||null}if(n.module){let t=Object.values(this.env.files).filter(t=>t.$qmlModule===n.module&&t.$qmlName===e&&t.$qmlVersion!==void 0);if(t.length){let r=o(t,n.version,n=>n.$qmlVersion);return r?this.runtimeRef(e,r):null}let r=this.env.modules[n.module];return r&&Object.prototype.hasOwnProperty.call(r,e)?this.runtimeRef(e,r[e]):null}let t=this.env.files[(n.dir?n.dir+"/":"")+e+".qml"];return t?this.runtimeRef(e,t):null}runtimeRef(n,e){let t=e&&e.$lazy?e():e;if(this.refByType.has(t))return this.refByType.get(t);let r=new u(n,"builtin",t,null,"$T["+this.refs.length+"]");return r.compiledQml=!0,this.refs.push(t),this.refByType.set(t,r),r}typeOf(n,e=null,t=""){if(t){let r=e.namespaces.get(t);for(let e of r?[r].concat(r.alternatives||[]):[]){let t=this.importedType(e,n)||this.transitiveType([e],n);if(t)return t}return null}if(this.types.has(n)&&!m.has(n))return this.types.get(n);if(!e)return null;for(let t of e.typeImports){let e=this.importedType(t,n);if(e)return e}return this.transitiveType(e.typeImports,n)||this.importedType({dir:e.dir},n)}transitiveType(n,e){for(let t of n)if(t&&t.qt)for(let n of d(t.qt)){let t=this.importedType({qt:n},e);if(t)return t}return null}emitDocument(n){return this.emitFile(n,!0),this.sharedFunctions(this.out.join(`
`))}}let S=new WeakMap,v={};function y(n,e,t,o,l,u){let p=u||v,d=S.get(p);if(!d)S.set(p,d=new Map);let m=e+`
`+t+`
`+n,_=u?function(n){let e=[];for(let t=n;t;t=t.$p)e.push(t[0]&&t[0].constructor);return e}(l):[],y=d.get(m);if(y&&y.roots.length===_.length&&y.roots.every((n,e)=>n===_[e]))return d.delete(m),d.set(m,y),y.result;let b=function(n,e,t,o,l,u){let p;try{r.parse.nowParsingFile=e,p=r.parse(n)}catch(e){return{errors:[{line:"number"==typeof e.line?e.line:0,col:"number"==typeof e.col?e.col:0,message:function(n,e){let t=String(n.message||n).split(`
`)[0].replace(/\s*\(line: .*$/,"").trim();if(/^Expected token /.test(t))return t;if(/^Unexpected token: eof\b/.test(t))return"Expected token `}'";let r=/^Unexpected token .*, expected punc (\S+)$/.exec(t);if(r)return"Expected token `"+(r[1]===")"||r[1]==="]"?",":r[1])+"'";let o="number"==typeof n.pos?n.pos-1:-1,i=(o>=0?e.slice(0,o).replace(/\s+$/,""):"").slice(-1);return/^Unexpected token: punc \(\}\)$/.test(t)?/[-+*\/%&|^<>=!~?,]/.test(i)?"Expected token `numeric literal'":i===":"?"Expected token `;'":"Unexpected token `}'":"Syntax error"}(e,n)}]}}if(!p[2]){let e=n.split(`
`);return{errors:[{line:e.length,col:e[e.length-1].length+1,message:"Expected token `numeric literal'"}]}}let d=new i("QmlObject",e).build(p);d.url=t||"QmlObject.qml",d.dir=function(n){let e=n.lastIndexOf("/");return e<0?"":n.slice(0,e)}(t||""),d.usesScopedQt=/createComponent|createQmlObject|resolvedUrl/.test(n),d.createsQmlObjects=n.includes("createQmlObject");let m=new h(d,o);if(u){let n=function(n,e,t){let r=[];for(let o=t,i=e;o;o=o.parent,i=i?i.$p:null){let e=new s(null,!!o.delegate);e.index=1e3+r.length;for(let n of Object.keys(o.ids))e.ids.set(n,o.ids[n]);let t=i?i[0]:null;if(t&&t.constructor&&t.constructor.$type){let r=new a(t.constructor.name,0,e,null);r.typeRef=n.runtimeRef(t.constructor.name,t.constructor),e.root=r}if(r.length)r[r.length-1].parent=e;r.push(e)}return r}(m,l,u);if(n.length)d.scopes[0].parent=n[0]}if(!d.root)return{errors:[{line:1,col:1,message:"Syntax error"}]};m.resolveTypes(d),m.expandElementValues(d),m.prepareConnections(d),f(m,d,!0);let _=m.emitDocument(d);if(m.errors.length){let n=m.errors.slice().sort((n,e)=>n.phase-e.phase||n.line-e.line||n.col-e.col)[0];return{errors:n.follow?[n,n.follow]:[n]}}let S=m.refs;return{Class:Function("JQ","$T",_)(c,S)}}(n,e,t,o,l,u);d.set(m,{roots:_,result:b});if(d.size>64)d.delete(d.keys().next().value);return b}c.Qt.$qmlCompiler={compile:y},n.exports={}},799(n,e,t){let r=t(820),o=t(484),i=t(632),{colorWrites:s}=t(234),{forIn:a}=t(523);function l(n,e){let t=n=>!n?!0:n instanceof i.AST_Constant||n instanceof i.AST_Lambda?!0:n instanceof i.AST_SymbolRef?!n.thedef||!n.thedef.undeclared||e(n.name):n instanceof i.AST_Array?n.elements.every(t):n instanceof i.AST_Object?n.properties.every(n=>n instanceof i.AST_ObjectGetter||n instanceof i.AST_ObjectSetter||n instanceof i.AST_ObjectKeyVal&&"string"==typeof n.key&&t(n.value)):n instanceof i.AST_UnaryPrefix?n.operator!=="delete"&&n.operator!=="++"&&n.operator!=="--"&&t(n.expression):n instanceof i.AST_Binary?t(n.left)&&t(n.right):n instanceof i.AST_Conditional?t(n.condition)&&t(n.consequent)&&t(n.alternative):n instanceof i.AST_Dot?t(n.expression):n instanceof i.AST_Template&&!n.tag&&n.expressions.every(t);return n.figure_out_scope(),n.body.every(n=>n instanceof i.AST_Defun||n instanceof i.AST_EmptyStatement||n instanceof i.AST_Directive||n instanceof i.AST_Definitions&&n.definitions.every(n=>t(n.value)))}let u=/^[ \t]*\.import[ \t]+("[^"\n]*"|'[^'\n]*'|[\w.]+)(?:[ \t]+\d+(?:\.\d+)?)?[ \t]+as[ \t]+([A-Za-z_$][\w$]*)[ \t]*;?[ \t]*$/;function f(n,e=[]){if(e.includes(n))throw Error("Recursive Qt.include: "+n);let t=r.readFileSync(n,"utf8").replace(/^﻿/,""),s=!1,a=[],l=t.replace(/^[ \t]*\.(pragma|import)\b.*$/gm,(n,e)=>{if(e==="pragma"&&/\blibrary\b/.test(n))s=!0;let t=e==="import"?u.exec(n):null;if(t)a.push({target:t[1].replace(/^["']|["']$/g,""),file:/^["']/.test(t[1]),as:t[2]});return""}),c;try{c=i.parse(l);if(l.includes("include")){let t=[];for(let s of c.body){let a=s instanceof i.AST_SimpleStatement&&s.body;if(!(a instanceof i.AST_Call)||a.expression.print_to_string()!=="Qt.include"||!(a.args[0]instanceof i.AST_String)||a.args.length>2){t.push(s);continue}let l=a.args[0].value,u=o.resolve(o.dirname(n),l);if(!/^[\w./-]+\.js$/.test(l)||o.isAbsolute(l)||l.split("/").includes("..")||!r.existsSync(u)){t.push(s);continue}let c=f(u,[...e,n]);t.push(...c.ast.body);if(a.args[1]){let n=a.args[1].print_to_string();t.push(...i.parse("("+n+")({status:0,OK:0,LOADING:1,NETWORK_ERROR:2,EXCEPTION:3})").body)}}c.body=t,l=c.print_to_string()}}catch(e){throw Error(n+": "+e.message)}return{source:l,library:s,imports:a,names:function(n){let e=[];for(let t of n.body)if(t instanceof i.AST_Defun||t instanceof i.AST_DefClass){if(t.name)e.push(t.name.name)}else if(t instanceof i.AST_Definitions)for(let n of t.definitions)if(n.name instanceof i.AST_SymbolDeclaration)e.push(n.name.name);return e}(c),ast:c}}function c(n){return i.parse("("+n+")").body[0].body}function p(n,e){return n instanceof i.AST_SymbolRef&&n.thedef&&n.thedef.undeclared&&!e.isGlobal(n.name)&&n.name!=="JQ"}n.exports={loadScript:f,emitScript:function(n,e,t,r){let o=f(e),u=["Qt","$c"].concat(o.imports.map(n=>n.as)),d=o.names.map(n=>"get "+n+"(){return "+n+"},set "+n+"($v){"+n+"=$v}").join(","),m=i.parse("(function("+u.join(",")+"){"+o.source+`
return{`+d+"}})");m.figure_out_scope();let _=m.globals.has("Promise");if(!o.library)m=m.transform(new i.TreeTransformer(function(n){if(n instanceof i.AST_Assign&&p(n.left,r))return n.right=n.right.transform(this),n.operator!=="="?n:new i.AST_Call({expression:c("JQ.sset"),args:[c("$c"),new i.AST_String({value:n.left.name}),n.right]});if(n instanceof i.AST_Unary&&(n.operator==="++"||n.operator==="--")&&p(n.expression,r))return n;if(n instanceof i.AST_UnaryPrefix&&n.operator==="typeof"&&p(n.expression,r))return c("typeof JQ.sctxValue($c,"+JSON.stringify(n.expression.name)+")");if(p(n,r))return c("JQ.sctx($c,"+JSON.stringify(n.name)+")")}));let h=(m=a(s(m))).print_to_string({beautify:!1,comments:!1,ascii_only:!1}).replace(/;$/,"");if(_)h="(function(Promise){return "+h+"})(JQ.Promise)";let S="["+o.imports.map(n=>r.importRef(n,e)).join(",")+"]",v=JSON.stringify(t||""),y=l(o.ast,r.isGlobal);return"const "+n+"=JQ.script("+v+","+o.library+","+h+",()=>"+S+(y?",true":"")+");JQ.scripts["+v+"]="+n+";"},isPure:l}},632(n,e,t){let r=[t(426),t(871),t(135),t(0),t(591),t(858)],o=["parse","TreeTransformer","TreeWalker"];for(let n of r[1].matchAll(/^var (AST_\w+)\s*=/gm))o.push(n[1]);let i={};Function("exports",r.join(`
`)+`
`+o.map(n=>"exports."+n+"="+n+";").join(`
`))(i),n.exports=i},234(n,e,t){let r=t(632),o=new Set(["r","g","b","a","hsvHue","hsvSaturation","hsvValue","hslHue","hslSaturation","hslLightness"]),i=n=>r.parse("("+n+")").body[0].body;n.exports={colorWrites:function(n){let e=new Set,t=!1;n=n.transform(new r.TreeTransformer(null,function(n){if(!(n instanceof r.AST_Assign)||n.operator!=="=")return;let s=n.left;if(!(s instanceof r.AST_Dot)||!o.has(s.property))return;t=!0;let a=s.expression,l=new r.AST_String({value:s.property});if(a instanceof r.AST_SymbolRef&&a.thedef&&!a.thedef.undeclared){let t=a.thedef;if(t.orig&&t.orig[0]instanceof r.AST_SymbolConst)e.add(t);let o=new r.AST_Arrow({argnames:[new r.AST_SymbolFunarg({name:"$n"})],body:[],value:new r.AST_Assign({operator:"=",left:new r.AST_SymbolRef({name:a.name,thedef:t}),right:new r.AST_SymbolRef({name:"$n"})})});return new r.AST_Call({start:n.start,end:n.end,expression:i("JQ.cset"),args:[a,l,n.right,o]})}return a instanceof r.AST_Dot?new r.AST_Call({start:n.start,end:n.end,expression:i("JQ.csetm"),args:[a.expression,new r.AST_String({value:a.property}),l,n.right]}):a instanceof r.AST_Sub?new r.AST_Call({start:n.start,end:n.end,expression:i("JQ.csetm"),args:[a.expression,a.property,l,n.right]}):new r.AST_Call({start:n.start,end:n.end,expression:i("JQ.cset"),args:[a,l,n.right,new r.AST_Null]})}));return!t||!e.size?n:n.transform(new r.TreeTransformer(null,function(n){if(n instanceof r.AST_Const&&n.definitions.some(n=>n.name&&n.name.thedef&&e.has(n.name.thedef)))return new r.AST_Let({start:n.start,end:n.end,definitions:n.definitions})}))}}},871(n){"use strict";n.exports=`/***********************************************************************

  A JavaScript tokenizer / parser / beautifier / compressor.
  https://github.com/mishoo/UglifyJS

  -------------------------------- (C) ---------------------------------

                           Author: Mihai Bazon
                         <mihai.bazon@gmail.com>
                       http://mihai.bazon.net/blog

  Distributed under the BSD license:

    Copyright 2012 (c) Mihai Bazon <mihai.bazon@gmail.com>

    Redistribution and use in source and binary forms, with or without
    modification, are permitted provided that the following conditions
    are met:

        * Redistributions of source code must retain the above
          copyright notice, this list of conditions and the following
          disclaimer.

        * Redistributions in binary form must reproduce the above
          copyright notice, this list of conditions and the following
          disclaimer in the documentation and/or other materials
          provided with the distribution.

    THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDER “AS IS” AND ANY
    EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
    IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
    PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER BE
    LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY,
    OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
    PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
    PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
    THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR
    TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF
    THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
    SUCH DAMAGE.

 ***********************************************************************/

"use strict";

function DEFNODE(type, props, methods, base) {
    if (typeof base === "undefined") base = AST_Node;
    props = props ? props.split(/\\s+/) : [];
    var self_props = props;
    if (base && base.PROPS) props = props.concat(base.PROPS);
    var code = [
        "return function AST_", type, "(props){",
        // not essential, but speeds up compress by a few percent
        "this._bits=0;",
        "if(props){",
    ];
    props.forEach(function(prop) {
        code.push("this.", prop, "=props.", prop, ";");
    });
    code.push("}");
    var proto = Object.create(base && base.prototype);
    if (methods.initialize || proto.initialize) code.push("this.initialize();");
    code.push("};");
    var ctor = new Function(code.join(""))();
    ctor.prototype = proto;
    ctor.prototype.CTOR = ctor;
    ctor.prototype.TYPE = ctor.TYPE = type;
    if (base) {
        ctor.BASE = base;
        base.SUBCLASSES.push(ctor);
    }
    ctor.DEFMETHOD = function(name, method) {
        this.prototype[name] = method;
    };
    ctor.PROPS = props;
    ctor.SELF_PROPS = self_props;
    ctor.SUBCLASSES = [];
    for (var name in methods) if (HOP(methods, name)) {
        if (/^\\$/.test(name)) {
            ctor[name.substr(1)] = methods[name];
        } else {
            ctor.DEFMETHOD(name, methods[name]);
        }
    }
    if (typeof exports !== "undefined") exports["AST_" + type] = ctor;
    return ctor;
}

var AST_Token = DEFNODE("Token", "type value line col pos endline endcol endpos nlb comments_before comments_after file raw", {
}, null);

var AST_Node = DEFNODE("Node", "start end", {
    _clone: function(deep) {
        if (deep) {
            var self = this.clone();
            return self.transform(new TreeTransformer(function(node) {
                if (node !== self) {
                    return node.clone(true);
                }
            }));
        }
        return new this.CTOR(this);
    },
    clone: function(deep) {
        return this._clone(deep);
    },
    $documentation: "Base class of all AST nodes",
    $propdoc: {
        start: "[AST_Token] The first token of this node",
        end: "[AST_Token] The last token of this node"
    },
    equals: function(node) {
        return this.TYPE == node.TYPE && this._equals(node);
    },
    walk: function(visitor) {
        visitor.visit(this);
    },
    _validate: function() {
        if (this.TYPE == "Node") throw new Error("should not instantiate AST_Node");
    },
    validate: function() {
        var ctor = this.CTOR;
        do {
            ctor.prototype._validate.call(this);
        } while (ctor = ctor.BASE);
    },
    validate_ast: function() {
        var marker = {};
        this.walk(new TreeWalker(function(node) {
            if (node.validate_visited === marker) {
                throw new Error(string_template("cannot reuse AST_{TYPE} from [{start}]", node));
            }
            node.validate_visited = marker;
        }));
    },
}, null);

DEF_BITPROPS(AST_Node, [
    // AST_Node
    "_optimized",
    "_squeezed",
    // AST_Call
    "call_only",
    // AST_Lambda
    "collapse_scanning",
    // AST_SymbolRef
    "defined",
    "evaluating",
    "falsy",
    // AST_SymbolRef
    "in_arg",
    // AST_Return
    "in_bool",
    // AST_SymbolRef
    "is_undefined",
    // AST_LambdaExpression
    // AST_LambdaDefinition
    "inlined",
    // AST_Lambda
    "length_read",
    // AST_Yield
    "nested",
    // AST_Lambda
    "new",
    // AST_Call
    // AST_PropAccess
    "optional",
    // AST_ClassProperty
    "private",
    // AST_Call
    "pure",
    // AST_Node
    "single_use",
    // AST_ClassProperty
    "static",
    // AST_Call
    // AST_PropAccess
    "terminal",
    "truthy",
    // AST_Scope
    "uses_eval",
    // AST_Scope
    "uses_with",
]);

(AST_Node.log_function = function(fn, verbose) {
    if (typeof fn != "function") {
        AST_Node.info = AST_Node.warn = noop;
        return;
    }
    var printed = Object.create(null);
    AST_Node.info = verbose ? function(text, props) {
        log("INFO: " + string_template(text, props));
    } : noop;
    AST_Node.warn = function(text, props) {
        log("WARN: " + string_template(text, props));
    };

    function log(msg) {
        if (printed[msg]) return;
        printed[msg] = true;
        fn(msg);
    }
})();

var restore_transforms = [];
AST_Node.enable_validation = function() {
    AST_Node.disable_validation();
    (function validate_transform(ctor) {
        ctor.SUBCLASSES.forEach(validate_transform);
        if (!HOP(ctor.prototype, "transform")) return;
        var transform = ctor.prototype.transform;
        ctor.prototype.transform = function(tw, in_list) {
            var node = transform.call(this, tw, in_list);
            if (node instanceof AST_Node) {
                node.validate();
            } else if (!(node === null || in_list && List.is_op(node))) {
                throw new Error("invalid transformed value: " + node);
            }
            return node;
        };
        restore_transforms.push(function() {
            ctor.prototype.transform = transform;
        });
    })(this);
};

AST_Node.disable_validation = function() {
    var restore;
    while (restore = restore_transforms.pop()) restore();
};

function all_equals(k, l) {
    return k.length == l.length && all(k, function(m, i) {
        return m.equals(l[i]);
    });
}

function list_equals(s, t) {
    return s.length == t.length && all(s, function(u, i) {
        return u == t[i];
    });
}

function prop_equals(u, v) {
    if (u === v) return true;
    if (u == null) return v == null;
    return u instanceof AST_Node && v instanceof AST_Node && u.equals(v);
}

/* -----[ statements ]----- */

var AST_Statement = DEFNODE("Statement", null, {
    $documentation: "Base class of all statements",
    _validate: function() {
        if (this.TYPE == "Statement") throw new Error("should not instantiate AST_Statement");
    },
});

var AST_Debugger = DEFNODE("Debugger", null, {
    $documentation: "Represents a debugger statement",
    _equals: return_true,
}, AST_Statement);

var AST_Directive = DEFNODE("Directive", "quote value", {
    $documentation: "Represents a directive, like \\"use strict\\";",
    $propdoc: {
        quote: "[string?] the original quote character",
        value: "[string] The value of this directive as a plain string (it's not an AST_String!)",
    },
    _equals: function(node) {
        return this.value == node.value;
    },
    _validate: function() {
        if (this.quote != null) {
            if (typeof this.quote != "string") throw new Error("quote must be string");
            if (!/^["']$/.test(this.quote)) throw new Error("invalid quote: " + this.quote);
        }
        if (typeof this.value != "string") throw new Error("value must be string");
    },
}, AST_Statement);

var AST_EmptyStatement = DEFNODE("EmptyStatement", null, {
    $documentation: "The empty statement (empty block or simply a semicolon)",
    _equals: return_true,
}, AST_Statement);

function is_statement(node) {
    return node instanceof AST_Statement
        && !(node instanceof AST_ClassExpression)
        && !(node instanceof AST_LambdaExpression);
}

function validate_expression(value, prop, multiple, allow_spread, allow_hole) {
    multiple = multiple ? "contain" : "be";
    if (!(value instanceof AST_Node)) throw new Error(prop + " must " + multiple + " AST_Node");
    if (value instanceof AST_DefaultValue) throw new Error(prop + " cannot " + multiple + " AST_DefaultValue");
    if (value instanceof AST_Destructured) throw new Error(prop + " cannot " + multiple + " AST_Destructured");
    if (value instanceof AST_Hole && !allow_hole) throw new Error(prop + " cannot " + multiple + " AST_Hole");
    if (value instanceof AST_Spread && !allow_spread) throw new Error(prop + " cannot " + multiple + " AST_Spread");
    if (is_statement(value)) throw new Error(prop + " cannot " + multiple + " AST_Statement");
    if (value instanceof AST_SymbolDeclaration) {
        throw new Error(prop + " cannot " + multiple + " AST_SymbolDeclaration");
    }
}

function must_be_expression(node, prop) {
    validate_expression(node[prop], prop);
}

var AST_SimpleStatement = DEFNODE("SimpleStatement", "body", {
    $documentation: "A statement consisting of an expression, i.e. a = 1 + 2",
    $propdoc: {
        body: "[AST_Node] an expression node (should not be instanceof AST_Statement)",
    },
    _equals: function(node) {
        return this.body.equals(node.body);
    },
    walk: function(visitor) {
        var node = this;
        visitor.visit(node, function() {
            node.body.walk(visitor);
        });
    },
    _validate: function() {
        must_be_expression(this, "body");
    },
}, AST_Statement);

var AST_BlockScope = DEFNODE("BlockScope", "_var_names enclosed functions make_def parent_scope variables", {
    $documentation: "Base class for all statements introducing a lexical scope",
    $propdoc: {
        enclosed: "[SymbolDef*/S] a list of all symbol definitions that are accessed from this scope or any inner scopes",
        functions: "[Dictionary/S] like \`variables\`, but only lists function declarations",
        parent_scope: "[AST_Scope?/S] link to the parent scope",
        variables: "[Dictionary/S] a map of name ---\x3e SymbolDef for all variables/functions defined in this scope",
    },
    clone: function(deep) {
        var node = this._clone(deep);
        if (this.enclosed) node.enclosed = this.enclosed.slice();
        if (this.functions) node.functions = this.functions.clone();
        if (this.variables) node.variables = this.variables.clone();
        return node;
    },
    pinned: function() {
        return this.resolve().pinned();
    },
    resolve: function() {
        return this.parent_scope.resolve();
    },
    _validate: function() {
        if (this.TYPE == "BlockScope") throw new Error("should not instantiate AST_BlockScope");
        if (this.parent_scope == null) return;
        if (!(this.parent_scope instanceof AST_BlockScope)) throw new Error("parent_scope must be AST_BlockScope");
        if (!(this.resolve() instanceof AST_Scope)) throw new Error("must be contained within AST_Scope");
    },
}, AST_Statement);

function walk_body(node, visitor) {
    node.body.forEach(function(node) {
        node.walk(visitor);
    });
}

var AST_Block = DEFNODE("Block", "body", {
    $documentation: "A body of statements (usually braced)",
    $propdoc: {
        body: "[AST_Statement*] an array of statements"
    },
    _equals: function(node) {
        return all_equals(this.body, node.body);
    },
    walk: function(visitor) {
        var node = this;
        visitor.visit(node, function() {
            walk_body(node, visitor);
        });
    },
    _validate: function() {
        if (this.TYPE == "Block") throw new Error("should not instantiate AST_Block");
        this.body.forEach(function(node) {
            if (!is_statement(node)) throw new Error("body must contain AST_Statement");
        });
    },
}, AST_BlockScope);

var AST_BlockStatement = DEFNODE("BlockStatement", null, {
    $documentation: "A block statement",
}, AST_Block);

var AST_StatementWithBody = DEFNODE("StatementWithBody", "body", {
    $documentation: "Base class for all statements that contain one nested body: \`For\`, \`ForIn\`, \`Do\`, \`While\`, \`With\`",
    $propdoc: {
        body: "[AST_Statement] the body; this should always be present, even if it's an AST_EmptyStatement"
    },
    _validate: function() {
        if (this.TYPE == "StatementWithBody") throw new Error("should not instantiate AST_StatementWithBody");
        if (!is_statement(this.body)) throw new Error("body must be AST_Statement");
    },
}, AST_BlockScope);

var AST_LabeledStatement = DEFNODE("LabeledStatement", "label", {
    $documentation: "Statement with a label",
    $propdoc: {
        label: "[AST_Label] a label definition"
    },
    _equals: function(node) {
        return this.label.equals(node.label)
            && this.body.equals(node.body);
    },
    walk: function(visitor) {
        var node = this;
        visitor.visit(node, function() {
            node.label.walk(visitor);
            node.body.walk(visitor);
        });
    },
    clone: function(deep) {
        var node = this._clone(deep);
        if (deep) {
            var label = node.label;
            var def = this.label;
            node.walk(new TreeWalker(function(node) {
                if (node instanceof AST_LoopControl) {
                    if (!node.label || node.label.thedef !== def) return;
                    node.label.thedef = label;
                    label.references.push(node);
                    return true;
                }
                if (node instanceof AST_Scope) return true;
            }));
        }
        return node;
    },
    _validate: function() {
        if (!(this.label instanceof AST_Label)) throw new Error("label must be AST_Label");
    },
}, AST_StatementWithBody);

var AST_IterationStatement = DEFNODE("IterationStatement", null, {
    $documentation: "Internal class.  All loops inherit from it.",
    _validate: function() {
        if (this.TYPE == "IterationStatement") throw new Error("should not instantiate AST_IterationStatement");
    },
}, AST_StatementWithBody);

var AST_DWLoop = DEFNODE("DWLoop", "condition", {
    $documentation: "Base class for do/while statements",
    $propdoc: {
        condition: "[AST_Node] the loop condition.  Should not be instanceof AST_Statement"
    },
    _equals: function(node) {
        return this.body.equals(node.body)
            && this.condition.equals(node.condition);
    },
    _validate: function() {
        if (this.TYPE == "DWLoop") throw new Error("should not instantiate AST_DWLoop");
        must_be_expression(this, "condition");
    },
}, AST_IterationStatement);

var AST_Do = DEFNODE("Do", null, {
    $documentation: "A \`do\` statement",
    walk: function(visitor) {
        var node = this;
        visitor.visit(node, function() {
            node.body.walk(visitor);
            node.condition.walk(visitor);
        });
    },
}, AST_DWLoop);

var AST_While = DEFNODE("While", null, {
    $documentation: "A \`while\` statement",
    walk: function(visitor) {
        var node = this;
        visitor.visit(node, function() {
            node.condition.walk(visitor);
            node.body.walk(visitor);
        });
    },
}, AST_DWLoop);

var AST_For = DEFNODE("For", "init condition step", {
    $documentation: "A \`for\` statement",
    $propdoc: {
        init: "[AST_Node?] the \`for\` initialization code, or null if empty",
        condition: "[AST_Node?] the \`for\` termination clause, or null if empty",
        step: "[AST_Node?] the \`for\` update clause, or null if empty"
    },
    _equals: function(node) {
        return prop_equals(this.init, node.init)
            && prop_equals(this.condition, node.condition)
            && prop_equals(this.step, node.step)
            && this.body.equals(node.body);
    },
    walk: function(visitor) {
        var node = this;
        visitor.visit(node, function() {
            if (node.init) node.init.walk(visitor);
            if (node.condition) node.condition.walk(visitor);
            if (node.step) node.step.walk(visitor);
            node.body.walk(visitor);
        });
    },
    _validate: function() {
        if (this.init != null) {
            if (!(this.init instanceof AST_Node)) throw new Error("init must be AST_Node");
            if (is_statement(this.init) && !(this.init instanceof AST_Definitions)) {
                throw new Error("init cannot be AST_Statement");
            }
        }
        if (this.condition != null) must_be_expression(this, "condition");
        if (this.step != null) must_be_expression(this, "step");
    },
}, AST_IterationStatement);

var AST_ForEnumeration = DEFNODE("ForEnumeration", "init object", {
    $documentation: "Base class for enumeration loops, i.e. \`for ... in\`, \`for ... of\` & \`for await ... of\`",
    $propdoc: {
        init: "[AST_Node] the assignment target during iteration",
        object: "[AST_Node] the object to iterate over"
    },
    _equals: function(node) {
        return this.init.equals(node.init)
            && this.object.equals(node.object)
            && this.body.equals(node.body);
    },
    walk: function(visitor) {
        var node = this;
        visitor.visit(node, function() {
            node.init.walk(visitor);
            node.object.walk(visitor);
            node.body.walk(visitor);
        });
    },
    _validate: function() {
        if (this.TYPE == "ForEnumeration") throw new Error("should not instantiate AST_ForEnumeration");
        if (this.init instanceof AST_Definitions) {
            if (this.init.definitions.length != 1) throw new Error("init must have single declaration");
        } else {
            validate_destructured(this.init, function(node) {
                if (!(node instanceof AST_PropAccess || node instanceof AST_SymbolRef)) {
                    throw new Error("init must be assignable: " + node.TYPE);
                }
            });
        }
        must_be_expression(this, "object");
    },
}, AST_IterationStatement);

var AST_ForIn = DEFNODE("ForIn", null, {
    $documentation: "A \`for ... in\` statement",
}, AST_ForEnumeration);

var AST_ForOf = DEFNODE("ForOf", null, {
    $documentation: "A \`for ... of\` statement",
}, AST_ForEnumeration);

var AST_ForAwaitOf = DEFNODE("ForAwaitOf", null, {
    $documentation: "A \`for await ... of\` statement",
}, AST_ForOf);

var AST_With = DEFNODE("With", "expression", {
    $documentation: "A \`with\` statement",
    $propdoc: {
        expression: "[AST_Node] the \`with\` expression"
    },
    _equals: function(node) {
        return this.expression.equals(node.expression)
            && this.body.equals(node.body);
    },
    walk: function(visitor) {
        var node = this;
        visitor.visit(node, function() {
            node.expression.walk(visitor);
            node.body.walk(visitor);
        });
    },
    _validate: function() {
        must_be_expression(this, "expression");
    },
}, AST_StatementWithBody);

/* -----[ scope and functions ]----- */

var AST_Scope = DEFNODE("Scope", "fn_defs may_call_this uses_eval uses_with", {
    $documentation: "Base class for all statements introducing a lambda scope",
    $propdoc: {
        uses_eval: "[boolean/S] tells whether this scope contains a direct call to the global \`eval\`",
        uses_with: "[boolean/S] tells whether this scope uses the \`with\` statement",
    },
    pinned: function() {
        return this.uses_eval || this.uses_with;
    },
    resolve: return_this,
    _validate: function() {
        if (this.TYPE == "Scope") throw new Error("should not instantiate AST_Scope");
    },
}, AST_Block);

var AST_Toplevel = DEFNODE("Toplevel", "globals", {
    $documentation: "The toplevel scope",
    $propdoc: {
        globals: "[Dictionary/S] a map of name ---\x3e SymbolDef for all undeclared names",
    },
    wrap: function(name) {
        var body = this.body;
        return parse([
            "(function(exports){'$ORIG';})(typeof ",
            name,
            "=='undefined'?(",
            name,
            "={}):",
            name,
            ");"
        ].join(""), {
            filename: "wrap=" + JSON.stringify(name)
        }).transform(new TreeTransformer(function(node) {
            if (node instanceof AST_Directive && node.value == "$ORIG") {
                return List.splice(body);
            }
        }));
    },
    enclose: function(args_values) {
        if (typeof args_values != "string") args_values = "";
        var index = args_values.indexOf(":");
        if (index < 0) index = args_values.length;
        var body = this.body;
        return parse([
            "(function(",
            args_values.slice(0, index),
            '){"$ORIG"})(',
            args_values.slice(index + 1),
            ")"
        ].join(""), {
            filename: "enclose=" + JSON.stringify(args_values)
        }).transform(new TreeTransformer(function(node) {
            if (node instanceof AST_Directive && node.value == "$ORIG") {
                return List.splice(body);
            }
        }));
    }
}, AST_Scope);

var AST_ClassInitBlock = DEFNODE("ClassInitBlock", null, {
    $documentation: "Value for \`class\` static initialization blocks",
}, AST_Scope);

var AST_Lambda = DEFNODE("Lambda", "argnames length_read rest safe_ids uses_arguments", {
    $documentation: "Base class for functions",
    $propdoc: {
        argnames: "[(AST_DefaultValue|AST_Destructured|AST_SymbolFunarg)*] array of function arguments and/or destructured literals",
        length_read: "[boolean/S] whether length property of this function is accessed",
        rest: "[(AST_Destructured|AST_SymbolFunarg)?] rest parameter, or null if absent",
        uses_arguments: "[boolean|number/S] whether this function accesses the arguments array",
    },
    each_argname: function(visit) {
        var tw = new TreeWalker(function(node) {
            if (node instanceof AST_DefaultValue) {
                node.name.walk(tw);
                return true;
            }
            if (node instanceof AST_DestructuredKeyVal) {
                node.value.walk(tw);
                return true;
            }
            if (node instanceof AST_SymbolFunarg) visit(node);
        });
        this.argnames.forEach(function(argname) {
            argname.walk(tw);
        });
        if (this.rest) this.rest.walk(tw);
    },
    _equals: function(node) {
        return prop_equals(this.rest, node.rest)
            && prop_equals(this.name, node.name)
            && prop_equals(this.value, node.value)
            && all_equals(this.argnames, node.argnames)
            && all_equals(this.body, node.body);
    },
    walk: function(visitor) {
        var node = this;
        visitor.visit(node, function() {
            if (node.name) node.name.walk(visitor);
            node.argnames.forEach(function(argname) {
                argname.walk(visitor);
            });
            if (node.rest) node.rest.walk(visitor);
            walk_body(node, visitor);
        });
    },
    _validate: function() {
        if (this.TYPE == "Lambda") throw new Error("should not instantiate AST_Lambda");
        this.argnames.forEach(function(node) {
            validate_destructured(node, function(node) {
                if (!(node instanceof AST_SymbolFunarg)) throw new Error("argnames must be AST_SymbolFunarg[]");
            }, true);
        });
        if (this.rest != null) validate_destructured(this.rest, function(node) {
            if (!(node instanceof AST_SymbolFunarg)) throw new Error("rest must be AST_SymbolFunarg");
        });
    },
}, AST_Scope);

var AST_Accessor = DEFNODE("Accessor", null, {
    $documentation: "A getter/setter function",
    _validate: function() {
        if (this.name != null) throw new Error("name must be null");
    },
}, AST_Lambda);

var AST_LambdaExpression = DEFNODE("LambdaExpression", "inlined", {
    $documentation: "Base class for function expressions",
    $propdoc: {
        inlined: "[boolean/S] whether this function has been inlined",
    },
    _validate: function() {
        if (this.TYPE == "LambdaExpression") throw new Error("should not instantiate AST_LambdaExpression");
    },
}, AST_Lambda);

function is_arrow(node) {
    return node instanceof AST_Arrow || node instanceof AST_AsyncArrow;
}

function is_async(node) {
    return node instanceof AST_AsyncArrow
        || node instanceof AST_AsyncDefun
        || node instanceof AST_AsyncFunction
        || node instanceof AST_AsyncGeneratorDefun
        || node instanceof AST_AsyncGeneratorFunction;
}

function is_generator(node) {
    return node instanceof AST_AsyncGeneratorDefun
        || node instanceof AST_AsyncGeneratorFunction
        || node instanceof AST_GeneratorDefun
        || node instanceof AST_GeneratorFunction;
}

function walk_lambda(node, tw) {
    if (is_arrow(node) && node.value) {
        node.value.walk(tw);
    } else {
        walk_body(node, tw);
    }
}

var AST_Arrow = DEFNODE("Arrow", "value", {
    $documentation: "An arrow function expression",
    $propdoc: {
        value: "[AST_Node?] simple return expression, or null if using function body.",
    },
    walk: function(visitor) {
        var node = this;
        visitor.visit(node, function() {
            node.argnames.forEach(function(argname) {
                argname.walk(visitor);
            });
            if (node.rest) node.rest.walk(visitor);
            if (node.value) {
                node.value.walk(visitor);
            } else {
                walk_body(node, visitor);
            }
        });
    },
    _validate: function() {
        if (this.name != null) throw new Error("name must be null");
        if (this.uses_arguments) throw new Error("uses_arguments must be false");
        if (this.value != null) {
            must_be_expression(this, "value");
            if (this.body.length) throw new Error("body must be empty if value exists");
        }
    },
}, AST_LambdaExpression);

var AST_AsyncArrow = DEFNODE("AsyncArrow", "value", {
    $documentation: "An asynchronous arrow function expression",
    $propdoc: {
        value: "[AST_Node?] simple return expression, or null if using function body.",
    },
    walk: function(visitor) {
        var node = this;
        visitor.visit(node, function() {
            node.argnames.forEach(function(argname) {
                argname.walk(visitor);
            });
            if (node.rest) node.rest.walk(visitor);
            if (node.value) {
                node.value.walk(visitor);
            } else {
                walk_body(node, visitor);
            }
        });
    },
    _validate: function() {
        if (this.name != null) throw new Error("name must be null");
        if (this.uses_arguments) throw new Error("uses_arguments must be false");
        if (this.value != null) {
            must_be_expression(this, "value");
            if (this.body.length) throw new Error("body must be empty if value exists");
        }
    },
}, AST_LambdaExpression);

var AST_AsyncFunction = DEFNODE("AsyncFunction", "name", {
    $documentation: "An asynchronous function expression",
    $propdoc: {
        name: "[AST_SymbolLambda?] the name of this function, or null if not specified",
    },
    _validate: function() {
        if (this.name != null) {
            if (!(this.name instanceof AST_SymbolLambda)) throw new Error("name must be AST_SymbolLambda");
        }
    },
}, AST_LambdaExpression);

var AST_AsyncGeneratorFunction = DEFNODE("AsyncGeneratorFunction", "name", {
    $documentation: "An asynchronous generator function expression",
    $propdoc: {
        name: "[AST_SymbolLambda?] the name of this function, or null if not specified",
    },
    _validate: function() {
        if (this.name != null) {
            if (!(this.name instanceof AST_SymbolLambda)) throw new Error("name must be AST_SymbolLambda");
        }
    },
}, AST_LambdaExpression);

var AST_Function = DEFNODE("Function", "name", {
    $documentation: "A function expression",
    $propdoc: {
        name: "[AST_SymbolLambda?] the name of this function, or null if not specified",
    },
    _validate: function() {
        if (this.name != null) {
            if (!(this.name instanceof AST_SymbolLambda)) throw new Error("name must be AST_SymbolLambda");
        }
    },
}, AST_LambdaExpression);

var AST_GeneratorFunction = DEFNODE("GeneratorFunction", "name", {
    $documentation: "A generator function expression",
    $propdoc: {
        name: "[AST_SymbolLambda?] the name of this function, or null if not specified",
    },
    _validate: function() {
        if (this.name != null) {
            if (!(this.name instanceof AST_SymbolLambda)) throw new Error("name must be AST_SymbolLambda");
        }
    },
}, AST_LambdaExpression);

var AST_LambdaDefinition = DEFNODE("LambdaDefinition", "inlined name", {
    $documentation: "Base class for function definitions",
    $propdoc: {
        inlined: "[boolean/S] whether this function has been inlined",
        name: "[AST_SymbolDefun] the name of this function",
    },
    _validate: function() {
        if (this.TYPE == "LambdaDefinition") throw new Error("should not instantiate AST_LambdaDefinition");
        if (!(this.name instanceof AST_SymbolDefun)) throw new Error("name must be AST_SymbolDefun");
    },
}, AST_Lambda);

var AST_AsyncDefun = DEFNODE("AsyncDefun", null, {
    $documentation: "An asynchronous function definition",
}, AST_LambdaDefinition);

var AST_AsyncGeneratorDefun = DEFNODE("AsyncGeneratorDefun", null, {
    $documentation: "An asynchronous generator function definition",
}, AST_LambdaDefinition);

var AST_Defun = DEFNODE("Defun", null, {
    $documentation: "A function definition",
}, AST_LambdaDefinition);

var AST_GeneratorDefun = DEFNODE("GeneratorDefun", null, {
    $documentation: "A generator function definition",
}, AST_LambdaDefinition);

/* -----[ classes ]----- */

var AST_Class = DEFNODE("Class", "extends name properties", {
    $documentation: "Base class for class literals",
    $propdoc: {
        extends: "[AST_Node?] the super class, or null if not specified",
        properties: "[AST_ClassProperty*] array of class properties",
    },
    _equals: function(node) {
        return prop_equals(this.name, node.name)
            && prop_equals(this.extends, node.extends)
            && all_equals(this.properties, node.properties);
    },
    resolve: function(def_class) {
        return def_class ? this : this.parent_scope.resolve();
    },
    walk: function(visitor) {
        var node = this;
        visitor.visit(node, function() {
            if (node.name) node.name.walk(visitor);
            if (node.extends) node.extends.walk(visitor);
            node.properties.forEach(function(prop) {
                prop.walk(visitor);
            });
        });
    },
    _validate: function() {
        if (this.TYPE == "Class") throw new Error("should not instantiate AST_Class");
        if (this.extends != null) must_be_expression(this, "extends");
        this.properties.forEach(function(node) {
            if (!(node instanceof AST_ClassProperty)) throw new Error("properties must contain AST_ClassProperty");
        });
    },
}, AST_BlockScope);

var AST_DefClass = DEFNODE("DefClass", null, {
    $documentation: "A class definition",
    $propdoc: {
        name: "[AST_SymbolDefClass] the name of this class",
    },
    _validate: function() {
        if (!(this.name instanceof AST_SymbolDefClass)) throw new Error("name must be AST_SymbolDefClass");
    },
}, AST_Class);

var AST_ClassExpression = DEFNODE("ClassExpression", null, {
    $documentation: "A class expression",
    $propdoc: {
        name: "[AST_SymbolClass?] the name of this class, or null if not specified",
    },
    _validate: function() {
        if (this.name != null) {
            if (!(this.name instanceof AST_SymbolClass)) throw new Error("name must be AST_SymbolClass");
        }
    },
}, AST_Class);

var AST_ClassProperty = DEFNODE("ClassProperty", "key private static value", {
    $documentation: "Base class for \`class\` properties",
    $propdoc: {
        key: "[string|AST_Node?] property name (AST_Node for computed property, null for initialization block)",
        private: "[boolean] whether this is a private property",
        static: "[boolean] whether this is a static property",
        value: "[AST_Node?] property value (AST_Accessor for getters/setters, AST_LambdaExpression for methods, null if not specified for fields)",
    },
    _equals: function(node) {
        return !this.private == !node.private
            && !this.static == !node.static
            && prop_equals(this.key, node.key)
            && prop_equals(this.value, node.value);
    },
    walk: function(visitor) {
        var node = this;
        visitor.visit(node, function() {
            if (node.key instanceof AST_Node) node.key.walk(visitor);
            if (node.value) node.value.walk(visitor);
        });
    },
    _validate: function() {
        if (this.TYPE == "ClassProperty") throw new Error("should not instantiate AST_ClassProperty");
        if (this instanceof AST_ClassInit) {
            if (this.key != null) throw new Error("key must be null");
        } else if (typeof this.key != "string") {
            if (!(this.key instanceof AST_Node)) throw new Error("key must be string or AST_Node");
            if (this.private) throw new Error("computed key cannot be private");
            must_be_expression(this, "key");
        } else if (this.private) {
            if (!/^#/.test(this.key)) throw new Error("private key must prefix with #");
        }
        if (this.value != null) {
            if (!(this.value instanceof AST_Node)) throw new Error("value must be AST_Node");
        }
    },
});

var AST_ClassField = DEFNODE("ClassField", null, {
    $documentation: "A \`class\` field",
    _validate: function() {
        if (this.value != null) must_be_expression(this, "value");
    },
}, AST_ClassProperty);

var AST_ClassGetter = DEFNODE("ClassGetter", null, {
    $documentation: "A \`class\` getter",
    _validate: function() {
        if (!(this.value instanceof AST_Accessor)) throw new Error("value must be AST_Accessor");
    },
}, AST_ClassProperty);

var AST_ClassSetter = DEFNODE("ClassSetter", null, {
    $documentation: "A \`class\` setter",
    _validate: function() {
        if (!(this.value instanceof AST_Accessor)) throw new Error("value must be AST_Accessor");
    },
}, AST_ClassProperty);

var AST_ClassMethod = DEFNODE("ClassMethod", null, {
    $documentation: "A \`class\` method",
    _validate: function() {
        if (!(this.value instanceof AST_LambdaExpression)) throw new Error("value must be AST_LambdaExpression");
        if (is_arrow(this.value)) throw new Error("value cannot be AST_Arrow or AST_AsyncArrow");
        if (this.value.name != null) throw new Error("name of class method's lambda must be null");
    },
}, AST_ClassProperty);

var AST_ClassInit = DEFNODE("ClassInit", null, {
    $documentation: "A \`class\` static initialization block",
    _validate: function() {
        if (!this.static) throw new Error("static must be true");
        if (!(this.value instanceof AST_ClassInitBlock)) throw new Error("value must be AST_ClassInitBlock");
    },
    initialize: function() {
        this.static = true;
    },
}, AST_ClassProperty);

/* -----[ JUMPS ]----- */

var AST_Jump = DEFNODE("Jump", null, {
    $documentation: "Base class for “jumps” (for now that's \`return\`, \`throw\`, \`break\` and \`continue\`)",
    _validate: function() {
        if (this.TYPE == "Jump") throw new Error("should not instantiate AST_Jump");
    },
}, AST_Statement);

var AST_Exit = DEFNODE("Exit", "value", {
    $documentation: "Base class for “exits” (\`return\` and \`throw\`)",
    $propdoc: {
        value: "[AST_Node?] the value returned or thrown by this statement; could be null for AST_Return"
    },
    _equals: function(node) {
        return prop_equals(this.value, node.value);
    },
    walk: function(visitor) {
        var node = this;
        visitor.visit(node, function() {
            if (node.value) node.value.walk(visitor);
        });
    },
    _validate: function() {
        if (this.TYPE == "Exit") throw new Error("should not instantiate AST_Exit");
    },
}, AST_Jump);

var AST_Return = DEFNODE("Return", null, {
    $documentation: "A \`return\` statement",
    _validate: function() {
        if (this.value != null) must_be_expression(this, "value");
    },
}, AST_Exit);

var AST_Throw = DEFNODE("Throw", null, {
    $documentation: "A \`throw\` statement",
    _validate: function() {
        must_be_expression(this, "value");
    },
}, AST_Exit);

var AST_LoopControl = DEFNODE("LoopControl", "label", {
    $documentation: "Base class for loop control statements (\`break\` and \`continue\`)",
    $propdoc: {
        label: "[AST_LabelRef?] the label, or null if none",
    },
    _equals: function(node) {
        return prop_equals(this.label, node.label);
    },
    walk: function(visitor) {
        var node = this;
        visitor.visit(node, function() {
            if (node.label) node.label.walk(visitor);
        });
    },
    _validate: function() {
        if (this.TYPE == "LoopControl") throw new Error("should not instantiate AST_LoopControl");
        if (this.label != null) {
            if (!(this.label instanceof AST_LabelRef)) throw new Error("label must be AST_LabelRef");
        }
    },
}, AST_Jump);

var AST_Break = DEFNODE("Break", null, {
    $documentation: "A \`break\` statement"
}, AST_LoopControl);

var AST_Continue = DEFNODE("Continue", null, {
    $documentation: "A \`continue\` statement"
}, AST_LoopControl);

/* -----[ IF ]----- */

var AST_If = DEFNODE("If", "condition alternative", {
    $documentation: "A \`if\` statement",
    $propdoc: {
        condition: "[AST_Node] the \`if\` condition",
        alternative: "[AST_Statement?] the \`else\` part, or null if not present"
    },
    _equals: function(node) {
        return this.body.equals(node.body)
            && this.condition.equals(node.condition)
            && prop_equals(this.alternative, node.alternative);
    },
    walk: function(visitor) {
        var node = this;
        visitor.visit(node, function() {
            node.condition.walk(visitor);
            node.body.walk(visitor);
            if (node.alternative) node.alternative.walk(visitor);
        });
    },
    _validate: function() {
        must_be_expression(this, "condition");
        if (this.alternative != null) {
            if (!is_statement(this.alternative)) throw new Error("alternative must be AST_Statement");
        }
    },
}, AST_StatementWithBody);

/* -----[ SWITCH ]----- */

var AST_Switch = DEFNODE("Switch", "expression", {
    $documentation: "A \`switch\` statement",
    $propdoc: {
        expression: "[AST_Node] the \`switch\` “discriminant”"
    },
    _equals: function(node) {
        return this.expression.equals(node.expression)
            && all_equals(this.body, node.body);
    },
    walk: function(visitor) {
        var node = this;
        visitor.visit(node, function() {
            node.expression.walk(visitor);
            walk_body(node, visitor);
        });
    },
    _validate: function() {
        must_be_expression(this, "expression");
        this.body.forEach(function(node) {
            if (!(node instanceof AST_SwitchBranch)) throw new Error("body must be AST_SwitchBranch[]");
        });
    },
}, AST_Block);

var AST_SwitchBranch = DEFNODE("SwitchBranch", null, {
    $documentation: "Base class for \`switch\` branches",
    _validate: function() {
        if (this.TYPE == "SwitchBranch") throw new Error("should not instantiate AST_SwitchBranch");
    },
}, AST_Block);

var AST_Default = DEFNODE("Default", null, {
    $documentation: "A \`default\` switch branch",
}, AST_SwitchBranch);

var AST_Case = DEFNODE("Case", "expression", {
    $documentation: "A \`case\` switch branch",
    $propdoc: {
        expression: "[AST_Node] the \`case\` expression"
    },
    _equals: function(node) {
        return this.expression.equals(node.expression)
            && all_equals(this.body, node.body);
    },
    walk: function(visitor) {
        var node = this;
        visitor.visit(node, function() {
            node.expression.walk(visitor);
            walk_body(node, visitor);
        });
    },
    _validate: function() {
        must_be_expression(this, "expression");
    },
}, AST_SwitchBranch);

/* -----[ EXCEPTIONS ]----- */

var AST_Try = DEFNODE("Try", "bcatch bfinally", {
    $documentation: "A \`try\` statement",
    $propdoc: {
        bcatch: "[AST_Catch?] the catch block, or null if not present",
        bfinally: "[AST_Finally?] the finally block, or null if not present"
    },
    _equals: function(node) {
        return all_equals(this.body, node.body)
            && prop_equals(this.bcatch, node.bcatch)
            && prop_equals(this.bfinally, node.bfinally);
    },
    walk: function(visitor) {
        var node = this;
        visitor.visit(node, function() {
            walk_body(node, visitor);
            if (node.bcatch) node.bcatch.walk(visitor);
            if (node.bfinally) node.bfinally.walk(visitor);
        });
    },
    _validate: function() {
        if (this.bcatch != null) {
            if (!(this.bcatch instanceof AST_Catch)) throw new Error("bcatch must be AST_Catch");
        }
        if (this.bfinally != null) {
            if (!(this.bfinally instanceof AST_Finally)) throw new Error("bfinally must be AST_Finally");
        }
    },
}, AST_Block);

var AST_Catch = DEFNODE("Catch", "argname", {
    $documentation: "A \`catch\` node; only makes sense as part of a \`try\` statement",
    $propdoc: {
        argname: "[(AST_Destructured|AST_SymbolCatch)?] symbol for the exception, or null if not present",
    },
    _equals: function(node) {
        return prop_equals(this.argname, node.argname)
            && all_equals(this.body, node.body);
    },
    walk: function(visitor) {
        var node = this;
        visitor.visit(node, function() {
            if (node.argname) node.argname.walk(visitor);
            walk_body(node, visitor);
        });
    },
    _validate: function() {
        if (this.argname != null) validate_destructured(this.argname, function(node) {
            if (!(node instanceof AST_SymbolCatch)) throw new Error("argname must be AST_SymbolCatch");
        });
    },
}, AST_Block);

var AST_Finally = DEFNODE("Finally", null, {
    $documentation: "A \`finally\` node; only makes sense as part of a \`try\` statement"
}, AST_Block);

/* -----[ VAR ]----- */

var AST_Definitions = DEFNODE("Definitions", "definitions", {
    $documentation: "Base class for \`var\` nodes (variable declarations/initializations)",
    $propdoc: {
        definitions: "[AST_VarDef*] array of variable definitions"
    },
    _equals: function(node) {
        return all_equals(this.definitions, node.definitions);
    },
    walk: function(visitor) {
        var node = this;
        visitor.visit(node, function() {
            node.definitions.forEach(function(defn) {
                defn.walk(visitor);
            });
        });
    },
    _validate: function() {
        if (this.TYPE == "Definitions") throw new Error("should not instantiate AST_Definitions");
        if (this.definitions.length < 1) throw new Error("must have at least one definition");
    },
}, AST_Statement);

var AST_Const = DEFNODE("Const", null, {
    $documentation: "A \`const\` statement",
    _validate: function() {
        this.definitions.forEach(function(node) {
            if (!(node instanceof AST_VarDef)) throw new Error("definitions must be AST_VarDef[]");
            validate_destructured(node.name, function(node) {
                if (!(node instanceof AST_SymbolConst)) throw new Error("name must be AST_SymbolConst");
            });
        });
    },
}, AST_Definitions);

var AST_Let = DEFNODE("Let", null, {
    $documentation: "A \`let\` statement",
    _validate: function() {
        this.definitions.forEach(function(node) {
            if (!(node instanceof AST_VarDef)) throw new Error("definitions must be AST_VarDef[]");
            validate_destructured(node.name, function(node) {
                if (!(node instanceof AST_SymbolLet)) throw new Error("name must be AST_SymbolLet");
            });
        });
    },
}, AST_Definitions);

var AST_Var = DEFNODE("Var", null, {
    $documentation: "A \`var\` statement",
    _validate: function() {
        this.definitions.forEach(function(node) {
            if (!(node instanceof AST_VarDef)) throw new Error("definitions must be AST_VarDef[]");
            validate_destructured(node.name, function(node) {
                if (!(node instanceof AST_SymbolVar)) throw new Error("name must be AST_SymbolVar");
            });
        });
    },
}, AST_Definitions);

var AST_VarDef = DEFNODE("VarDef", "name value", {
    $documentation: "A variable declaration; only appears in a AST_Definitions node",
    $propdoc: {
        name: "[AST_Destructured|AST_SymbolVar] name of the variable",
        value: "[AST_Node?] initializer, or null of there's no initializer",
    },
    _equals: function(node) {
        return this.name.equals(node.name)
            && prop_equals(this.value, node.value);
    },
    walk: function(visitor) {
        var node = this;
        visitor.visit(node, function() {
            node.name.walk(visitor);
            if (node.value) node.value.walk(visitor);
        });
    },
    _validate: function() {
        if (this.value != null) must_be_expression(this, "value");
    },
});

/* -----[ OTHER ]----- */

var AST_ExportDeclaration = DEFNODE("ExportDeclaration", "body", {
    $documentation: "An \`export\` statement",
    $propdoc: {
        body: "[AST_DefClass|AST_Definitions|AST_LambdaDefinition] the statement to export",
    },
    _equals: function(node) {
        return this.body.equals(node.body);
    },
    walk: function(visitor) {
        var node = this;
        visitor.visit(node, function() {
            node.body.walk(visitor);
        });
    },
    _validate: function() {
        if (!(this.body instanceof AST_DefClass
            || this.body instanceof AST_Definitions
            || this.body instanceof AST_LambdaDefinition)) {
            throw new Error("body must be AST_DefClass, AST_Definitions or AST_LambdaDefinition");
        }
    },
}, AST_Statement);

var AST_ExportDefault = DEFNODE("ExportDefault", "body", {
    $documentation: "An \`export default\` statement",
    $propdoc: {
        body: "[AST_Node] the default export",
    },
    _equals: function(node) {
        return this.body.equals(node.body);
    },
    walk: function(visitor) {
        var node = this;
        visitor.visit(node, function() {
            node.body.walk(visitor);
        });
    },
    _validate: function() {
        if (!(this.body instanceof AST_DefClass || this.body instanceof AST_LambdaDefinition)) {
            must_be_expression(this, "body");
        }
    },
}, AST_Statement);

var AST_ExportForeign = DEFNODE("ExportForeign", "aliases keys path", {
    $documentation: "An \`export ... from '...'\` statement",
    $propdoc: {
        aliases: "[AST_String*] array of aliases to export",
        keys: "[AST_String*] array of keys to import",
        path: "[AST_String] the path to import module",
    },
    _equals: function(node) {
        return this.path.equals(node.path)
            && all_equals(this.aliases, node.aliases)
            && all_equals(this.keys, node.keys);
    },
    _validate: function() {
        if (this.aliases.length != this.keys.length) {
            throw new Error("aliases:key length mismatch: " + this.aliases.length + " != " + this.keys.length);
        }
        this.aliases.forEach(function(name) {
            if (!(name instanceof AST_String)) throw new Error("aliases must contain AST_String");
        });
        this.keys.forEach(function(name) {
            if (!(name instanceof AST_String)) throw new Error("keys must contain AST_String");
        });
        if (!(this.path instanceof AST_String)) throw new Error("path must be AST_String");
    },
}, AST_Statement);

var AST_ExportReferences = DEFNODE("ExportReferences", "properties", {
    $documentation: "An \`export { ... }\` statement",
    $propdoc: {
        properties: "[AST_SymbolExport*] array of aliases to export",
    },
    _equals: function(node) {
        return all_equals(this.properties, node.properties);
    },
    walk: function(visitor) {
        var node = this;
        visitor.visit(node, function() {
            node.properties.forEach(function(prop) {
                prop.walk(visitor);
            });
        });
    },
    _validate: function() {
        this.properties.forEach(function(prop) {
            if (!(prop instanceof AST_SymbolExport)) throw new Error("properties must contain AST_SymbolExport");
        });
    },
}, AST_Statement);

var AST_Import = DEFNODE("Import", "all default path properties", {
    $documentation: "An \`import\` statement",
    $propdoc: {
        all: "[AST_SymbolImport?] the imported namespace, or null if not specified",
        default: "[AST_SymbolImport?] the alias for default \`export\`, or null if not specified",
        path: "[AST_String] the path to import module",
        properties: "[(AST_SymbolImport*)?] array of aliases, or null if not specified",
    },
    _equals: function(node) {
        return this.path.equals(node.path)
            && prop_equals(this.all, node.all)
            && prop_equals(this.default, node.default)
            && !this.properties == !node.properties
            && (!this.properties || all_equals(this.properties, node.properties));
    },
    walk: function(visitor) {
        var node = this;
        visitor.visit(node, function() {
            if (node.all) node.all.walk(visitor);
            if (node.default) node.default.walk(visitor);
            if (node.properties) node.properties.forEach(function(prop) {
                prop.walk(visitor);
            });
        });
    },
    _validate: function() {
        if (this.all != null) {
            if (!(this.all instanceof AST_SymbolImport)) throw new Error("all must be AST_SymbolImport");
            if (this.properties != null) throw new Error("cannot import both * and {} in the same statement");
        }
        if (this.default != null) {
            if (!(this.default instanceof AST_SymbolImport)) throw new Error("default must be AST_SymbolImport");
            if (this.default.key.value !== "") throw new Error("invalid default key: " + this.default.key.value);
        }
        if (!(this.path instanceof AST_String)) throw new Error("path must be AST_String");
        if (this.properties != null) this.properties.forEach(function(node) {
            if (!(node instanceof AST_SymbolImport)) throw new Error("properties must contain AST_SymbolImport");
        });
    },
}, AST_Statement);

var AST_DefaultValue = DEFNODE("DefaultValue", "name value", {
    $documentation: "A default value declaration",
    $propdoc: {
        name: "[AST_Destructured|AST_SymbolDeclaration] name of the variable",
        value: "[AST_Node] value to assign if variable is \`undefined\`",
    },
    _equals: function(node) {
        return this.name.equals(node.name)
            && this.value.equals(node.value);
    },
    walk: function(visitor) {
        var node = this;
        visitor.visit(node, function() {
            node.name.walk(visitor);
            node.value.walk(visitor);
        });
    },
    _validate: function() {
        must_be_expression(this, "value");
    },
});

function must_be_expressions(node, prop, allow_spread, allow_hole) {
    node[prop].forEach(function(node) {
        validate_expression(node, prop, true, allow_spread, allow_hole);
    });
}

var AST_Call = DEFNODE("Call", "args expression optional pure terminal", {
    $documentation: "A function call expression",
    $propdoc: {
        args: "[AST_Node*] array of arguments",
        expression: "[AST_Node] expression to invoke as function",
        optional: "[boolean] whether the expression is optional chaining",
        pure: "[boolean/S] marker for side-effect-free call expression",
        terminal: "[boolean] whether the chain has ended",
    },
    _equals: function(node) {
        return !this.optional == !node.optional
            && this.expression.equals(node.expression)
            && all_equals(this.args, node.args);
    },
    walk: function(visitor) {
        var node = this;
        visitor.visit(node, function() {
            node.expression.walk(visitor);
            node.args.forEach(function(arg) {
                arg.walk(visitor);
            });
        });
    },
    _validate: function() {
        must_be_expression(this, "expression");
        must_be_expressions(this, "args", true);
    },
});

var AST_New = DEFNODE("New", null, {
    $documentation: "An object instantiation.  Derives from a function call since it has exactly the same properties",
    _validate: function() {
        if (this.optional) throw new Error("optional must be false");
        if (this.terminal) throw new Error("terminal must be false");
    },
}, AST_Call);

var AST_Sequence = DEFNODE("Sequence", "expressions", {
    $documentation: "A sequence expression (comma-separated expressions)",
    $propdoc: {
        expressions: "[AST_Node*] array of expressions (at least two)",
    },
    _equals: function(node) {
        return all_equals(this.expressions, node.expressions);
    },
    walk: function(visitor) {
        var node = this;
        visitor.visit(node, function() {
            node.expressions.forEach(function(expr) {
                expr.walk(visitor);
            });
        });
    },
    _validate: function() {
        if (this.expressions.length < 2) throw new Error("expressions must contain multiple elements");
        must_be_expressions(this, "expressions");
    },
});

function root_expr(prop) {
    while (prop instanceof AST_PropAccess) prop = prop.expression;
    return prop;
}

var AST_PropAccess = DEFNODE("PropAccess", "expression optional property terminal", {
    $documentation: "Base class for property access expressions, i.e. \`a.foo\` or \`a[\\"foo\\"]\`",
    $propdoc: {
        expression: "[AST_Node] the “container” expression",
        optional: "[boolean] whether the expression is optional chaining",
        property: "[AST_Node|string] the property to access.  For AST_Dot this is always a plain string, while for AST_Sub it's an arbitrary AST_Node",
        terminal: "[boolean] whether the chain has ended",
    },
    _equals: function(node) {
        return !this.optional == !node.optional
            && prop_equals(this.property, node.property)
            && this.expression.equals(node.expression);
    },
    get_property: function() {
        var p = this.property;
        if (p instanceof AST_Constant) return p.value;
        if (p instanceof AST_UnaryPrefix && p.operator == "void" && p.expression instanceof AST_Constant) return;
        return p;
    },
    _validate: function() {
        if (this.TYPE == "PropAccess") throw new Error("should not instantiate AST_PropAccess");
        must_be_expression(this, "expression");
    },
});

var AST_Dot = DEFNODE("Dot", "quoted", {
    $documentation: "A dotted property access expression",
    $propdoc: {
        quoted: "[boolean] whether property is transformed from a quoted string",
    },
    walk: function(visitor) {
        var node = this;
        visitor.visit(node, function() {
            node.expression.walk(visitor);
        });
    },
    _validate: function() {
        if (typeof this.property != "string") throw new Error("property must be string");
    },
}, AST_PropAccess);

var AST_Sub = DEFNODE("Sub", null, {
    $documentation: "Index-style property access, i.e. \`a[\\"foo\\"]\`",
    walk: function(visitor) {
        var node = this;
        visitor.visit(node, function() {
            node.expression.walk(visitor);
            node.property.walk(visitor);
        });
    },
    _validate: function() {
        must_be_expression(this, "property");
    },
}, AST_PropAccess);

var AST_Spread = DEFNODE("Spread", "expression", {
    $documentation: "Spread expression in array/object literals or function calls",
    $propdoc: {
        expression: "[AST_Node] expression to be expanded",
    },
    _equals: function(node) {
        return this.expression.equals(node.expression);
    },
    walk: function(visitor) {
        var node = this;
        visitor.visit(node, function() {
            node.expression.walk(visitor);
        });
    },
    _validate: function() {
        must_be_expression(this, "expression");
    },
});

var AST_Unary = DEFNODE("Unary", "operator expression", {
    $documentation: "Base class for unary expressions",
    $propdoc: {
        operator: "[string] the operator",
        expression: "[AST_Node] expression that this unary operator applies to",
    },
    _equals: function(node) {
        return this.operator == node.operator
            && this.expression.equals(node.expression);
    },
    walk: function(visitor) {
        var node = this;
        visitor.visit(node, function() {
            node.expression.walk(visitor);
        });
    },
    _validate: function() {
        if (this.TYPE == "Unary") throw new Error("should not instantiate AST_Unary");
        if (typeof this.operator != "string") throw new Error("operator must be string");
        must_be_expression(this, "expression");
    },
});

var AST_UnaryPrefix = DEFNODE("UnaryPrefix", null, {
    $documentation: "Unary prefix expression, i.e. \`typeof i\` or \`++i\`"
}, AST_Unary);

var AST_UnaryPostfix = DEFNODE("UnaryPostfix", null, {
    $documentation: "Unary postfix expression, i.e. \`i++\`"
}, AST_Unary);

var AST_Binary = DEFNODE("Binary", "operator left right", {
    $documentation: "Binary expression, i.e. \`a + b\`",
    $propdoc: {
        left: "[AST_Node] left-hand side expression",
        operator: "[string] the operator",
        right: "[AST_Node] right-hand side expression"
    },
    _equals: function(node) {
        return this.operator == node.operator
            && this.left.equals(node.left)
            && this.right.equals(node.right);
    },
    walk: function(visitor) {
        var node = this;
        visitor.visit(node, function() {
            node.left.walk(visitor);
            node.right.walk(visitor);
        });
    },
    _validate: function() {
        if (!(this instanceof AST_Assign)) must_be_expression(this, "left");
        if (typeof this.operator != "string") throw new Error("operator must be string");
        must_be_expression(this, "right");
    },
});

var AST_Conditional = DEFNODE("Conditional", "condition consequent alternative", {
    $documentation: "Conditional expression using the ternary operator, i.e. \`a ? b : c\`",
    $propdoc: {
        condition: "[AST_Node]",
        consequent: "[AST_Node]",
        alternative: "[AST_Node]"
    },
    _equals: function(node) {
        return this.condition.equals(node.condition)
            && this.consequent.equals(node.consequent)
            && this.alternative.equals(node.alternative);
    },
    walk: function(visitor) {
        var node = this;
        visitor.visit(node, function() {
            node.condition.walk(visitor);
            node.consequent.walk(visitor);
            node.alternative.walk(visitor);
        });
    },
    _validate: function() {
        must_be_expression(this, "condition");
        must_be_expression(this, "consequent");
        must_be_expression(this, "alternative");
    },
});

var AST_Assign = DEFNODE("Assign", null, {
    $documentation: "An assignment expression — \`a = b + 5\`",
    _validate: function() {
        if (this.operator.indexOf("=") < 0) throw new Error('operator must contain "="');
        if (this.left instanceof AST_Destructured) {
            if (this.operator != "=") throw new Error("invalid destructuring operator: " + this.operator);
            validate_destructured(this.left, function(node) {
                if (!(node instanceof AST_PropAccess || node instanceof AST_SymbolRef)) {
                    throw new Error("left must be assignable: " + node.TYPE);
                }
            });
        } else if (!(this.left instanceof AST_Infinity
            || this.left instanceof AST_NaN
            || this.left instanceof AST_PropAccess && !this.left.optional
            || this.left instanceof AST_SymbolRef
            || this.left instanceof AST_Undefined)) {
            throw new Error("left must be assignable");
        }
    },
}, AST_Binary);

var AST_Await = DEFNODE("Await", "expression", {
    $documentation: "An await expression",
    $propdoc: {
        expression: "[AST_Node] expression with Promise to resolve on",
    },
    _equals: function(node) {
        return this.expression.equals(node.expression);
    },
    walk: function(visitor) {
        var node = this;
        visitor.visit(node, function() {
            node.expression.walk(visitor);
        });
    },
    _validate: function() {
        must_be_expression(this, "expression");
    },
});

var AST_Yield = DEFNODE("Yield", "expression nested", {
    $documentation: "A yield expression",
    $propdoc: {
        expression: "[AST_Node?] return value for iterator, or null if undefined",
        nested: "[boolean] whether to iterate over expression as generator",
    },
    _equals: function(node) {
        return !this.nested == !node.nested
            && prop_equals(this.expression, node.expression);
    },
    walk: function(visitor) {
        var node = this;
        visitor.visit(node, function() {
            if (node.expression) node.expression.walk(visitor);
        });
    },
    _validate: function() {
        if (this.expression != null) {
            must_be_expression(this, "expression");
        } else if (this.nested) {
            throw new Error("yield* must contain expression");
        }
    },
});

/* -----[ LITERALS ]----- */

var AST_Array = DEFNODE("Array", "elements", {
    $documentation: "An array literal",
    $propdoc: {
        elements: "[AST_Node*] array of elements"
    },
    _equals: function(node) {
        return all_equals(this.elements, node.elements);
    },
    walk: function(visitor) {
        var node = this;
        visitor.visit(node, function() {
            node.elements.forEach(function(element) {
                element.walk(visitor);
            });
        });
    },
    _validate: function() {
        must_be_expressions(this, "elements", true, true);
    },
});

var AST_Destructured = DEFNODE("Destructured", "rest", {
    $documentation: "Base class for destructured literal",
    $propdoc: {
        rest: "[(AST_Destructured|AST_SymbolDeclaration|AST_SymbolRef)?] rest parameter, or null if absent",
    },
    _validate: function() {
        if (this.TYPE == "Destructured") throw new Error("should not instantiate AST_Destructured");
    },
});

function validate_destructured(node, check, allow_default) {
    if (node instanceof AST_DefaultValue && allow_default) return validate_destructured(node.name, check);
    if (node instanceof AST_Destructured) {
        if (node.rest != null) validate_destructured(node.rest, check);
        if (node instanceof AST_DestructuredArray) return node.elements.forEach(function(node) {
            if (!(node instanceof AST_Hole)) validate_destructured(node, check, true);
        });
        if (node instanceof AST_DestructuredObject) return node.properties.forEach(function(prop) {
            validate_destructured(prop.value, check, true);
        });
    }
    check(node);
}

var AST_DestructuredArray = DEFNODE("DestructuredArray", "elements", {
    $documentation: "A destructured array literal",
    $propdoc: {
        elements: "[(AST_DefaultValue|AST_Destructured|AST_SymbolDeclaration|AST_SymbolRef)*] array of elements",
    },
    _equals: function(node) {
        return prop_equals(this.rest, node.rest)
            && all_equals(this.elements, node.elements);
    },
    walk: function(visitor) {
        var node = this;
        visitor.visit(node, function() {
            node.elements.forEach(function(element) {
                element.walk(visitor);
            });
            if (node.rest) node.rest.walk(visitor);
        });
    },
}, AST_Destructured);

var AST_DestructuredKeyVal = DEFNODE("DestructuredKeyVal", "key value", {
    $documentation: "A key: value destructured property",
    $propdoc: {
        key: "[string|AST_Node] property name.  For computed property this is an AST_Node.",
        value: "[AST_DefaultValue|AST_Destructured|AST_SymbolDeclaration|AST_SymbolRef] property value",
    },
    _equals: function(node) {
        return prop_equals(this.key, node.key)
            && this.value.equals(node.value);
    },
    walk: function(visitor) {
        var node = this;
        visitor.visit(node, function() {
            if (node.key instanceof AST_Node) node.key.walk(visitor);
            node.value.walk(visitor);
        });
    },
    _validate: function() {
        if (typeof this.key != "string") {
            if (!(this.key instanceof AST_Node)) throw new Error("key must be string or AST_Node");
            must_be_expression(this, "key");
        }
        if (!(this.value instanceof AST_Node)) throw new Error("value must be AST_Node");
    },
});

var AST_DestructuredObject = DEFNODE("DestructuredObject", "properties", {
    $documentation: "A destructured object literal",
    $propdoc: {
        properties: "[AST_DestructuredKeyVal*] array of properties",
    },
    _equals: function(node) {
        return prop_equals(this.rest, node.rest)
            && all_equals(this.properties, node.properties);
    },
    walk: function(visitor) {
        var node = this;
        visitor.visit(node, function() {
            node.properties.forEach(function(prop) {
                prop.walk(visitor);
            });
            if (node.rest) node.rest.walk(visitor);
        });
    },
    _validate: function() {
        this.properties.forEach(function(node) {
            if (!(node instanceof AST_DestructuredKeyVal)) throw new Error("properties must be AST_DestructuredKeyVal[]");
        });
    },
}, AST_Destructured);

var AST_Object = DEFNODE("Object", "properties", {
    $documentation: "An object literal",
    $propdoc: {
        properties: "[(AST_ObjectProperty|AST_Spread)*] array of properties"
    },
    _equals: function(node) {
        return all_equals(this.properties, node.properties);
    },
    walk: function(visitor) {
        var node = this;
        visitor.visit(node, function() {
            node.properties.forEach(function(prop) {
                prop.walk(visitor);
            });
        });
    },
    _validate: function() {
        this.properties.forEach(function(node) {
            if (!(node instanceof AST_ObjectProperty || node instanceof AST_Spread)) {
                throw new Error("properties must contain AST_ObjectProperty and/or AST_Spread only");
            }
        });
    },
});

var AST_ObjectProperty = DEFNODE("ObjectProperty", "key value", {
    $documentation: "Base class for literal object properties",
    $propdoc: {
        key: "[string|AST_Node] property name.  For computed property this is an AST_Node.",
        value: "[AST_Node] property value.  For getters and setters this is an AST_Accessor.",
    },
    _equals: function(node) {
        return prop_equals(this.key, node.key)
            && this.value.equals(node.value);
    },
    walk: function(visitor) {
        var node = this;
        visitor.visit(node, function() {
            if (node.key instanceof AST_Node) node.key.walk(visitor);
            node.value.walk(visitor);
        });
    },
    _validate: function() {
        if (this.TYPE == "ObjectProperty") throw new Error("should not instantiate AST_ObjectProperty");
        if (typeof this.key != "string") {
            if (!(this.key instanceof AST_Node)) throw new Error("key must be string or AST_Node");
            must_be_expression(this, "key");
        }
        if (!(this.value instanceof AST_Node)) throw new Error("value must be AST_Node");
    },
});

var AST_ObjectKeyVal = DEFNODE("ObjectKeyVal", null, {
    $documentation: "A key: value object property",
    _validate: function() {
        must_be_expression(this, "value");
    },
}, AST_ObjectProperty);

var AST_ObjectMethod = DEFNODE("ObjectMethod", null, {
    $documentation: "A key(){} object property",
    _validate: function() {
        if (!(this.value instanceof AST_LambdaExpression)) throw new Error("value must be AST_LambdaExpression");
        if (is_arrow(this.value)) throw new Error("value cannot be AST_Arrow or AST_AsyncArrow");
        if (this.value.name != null) throw new Error("name of object method's lambda must be null");
    },
}, AST_ObjectKeyVal);

var AST_ObjectSetter = DEFNODE("ObjectSetter", null, {
    $documentation: "An object setter property",
    _validate: function() {
        if (!(this.value instanceof AST_Accessor)) throw new Error("value must be AST_Accessor");
    },
}, AST_ObjectProperty);

var AST_ObjectGetter = DEFNODE("ObjectGetter", null, {
    $documentation: "An object getter property",
    _validate: function() {
        if (!(this.value instanceof AST_Accessor)) throw new Error("value must be AST_Accessor");
    },
}, AST_ObjectProperty);

var AST_Symbol = DEFNODE("Symbol", "scope name thedef", {
    $documentation: "Base class for all symbols",
    $propdoc: {
        name: "[string] name of this symbol",
        scope: "[AST_Scope/S] the current scope (not necessarily the definition scope)",
        thedef: "[SymbolDef/S] the definition of this symbol"
    },
    _equals: function(node) {
        return this.thedef ? this.thedef === node.thedef : this.name == node.name;
    },
    _validate: function() {
        if (this.TYPE == "Symbol") throw new Error("should not instantiate AST_Symbol");
        if (typeof this.name != "string") throw new Error("name must be string");
    },
});

var AST_SymbolDeclaration = DEFNODE("SymbolDeclaration", "init", {
    $documentation: "A declaration symbol (symbol in var, function name or argument, symbol in catch)",
}, AST_Symbol);

var AST_SymbolConst = DEFNODE("SymbolConst", null, {
    $documentation: "Symbol defining a constant",
}, AST_SymbolDeclaration);

var AST_SymbolImport = DEFNODE("SymbolImport", "key", {
    $documentation: "Symbol defined by an \`import\` statement",
    $propdoc: {
        key: "[AST_String] the original \`export\` name",
    },
    _equals: function(node) {
        return this.name == node.name
            && this.key.equals(node.key);
    },
    _validate: function() {
        if (!(this.key instanceof AST_String)) throw new Error("key must be AST_String");
    },
}, AST_SymbolConst);

var AST_SymbolLet = DEFNODE("SymbolLet", null, {
    $documentation: "Symbol defining a lexical-scoped variable",
}, AST_SymbolDeclaration);

var AST_SymbolVar = DEFNODE("SymbolVar", null, {
    $documentation: "Symbol defining a variable",
}, AST_SymbolDeclaration);

var AST_SymbolFunarg = DEFNODE("SymbolFunarg", "unused", {
    $documentation: "Symbol naming a function argument",
}, AST_SymbolVar);

var AST_SymbolDefun = DEFNODE("SymbolDefun", null, {
    $documentation: "Symbol defining a function",
}, AST_SymbolDeclaration);

var AST_SymbolLambda = DEFNODE("SymbolLambda", null, {
    $documentation: "Symbol naming a function expression",
}, AST_SymbolDeclaration);

var AST_SymbolDefClass = DEFNODE("SymbolDefClass", null, {
    $documentation: "Symbol defining a class",
}, AST_SymbolConst);

var AST_SymbolClass = DEFNODE("SymbolClass", null, {
    $documentation: "Symbol naming a class expression",
}, AST_SymbolConst);

var AST_SymbolCatch = DEFNODE("SymbolCatch", null, {
    $documentation: "Symbol naming the exception in catch",
}, AST_SymbolDeclaration);

var AST_Label = DEFNODE("Label", "references", {
    $documentation: "Symbol naming a label (declaration)",
    $propdoc: {
        references: "[AST_LoopControl*] a list of nodes referring to this label"
    },
    initialize: function() {
        this.references = [];
        this.thedef = this;
    },
}, AST_Symbol);

var AST_SymbolRef = DEFNODE("SymbolRef", "fixed in_arg redef", {
    $documentation: "Reference to some symbol (not definition/declaration)",
}, AST_Symbol);

var AST_SymbolExport = DEFNODE("SymbolExport", "alias", {
    $documentation: "Reference in an \`export\` statement",
    $propdoc: {
        alias: "[AST_String] the \`export\` alias",
    },
    _equals: function(node) {
        return this.name == node.name
            && this.alias.equals(node.alias);
    },
    _validate: function() {
        if (!(this.alias instanceof AST_String)) throw new Error("alias must be AST_String");
    },
}, AST_SymbolRef);

var AST_LabelRef = DEFNODE("LabelRef", null, {
    $documentation: "Reference to a label symbol",
}, AST_Symbol);

var AST_ObjectIdentity = DEFNODE("ObjectIdentity", null, {
    $documentation: "Base class for \`super\` & \`this\`",
    _equals: return_true,
    _validate: function() {
        if (this.TYPE == "ObjectIdentity") throw new Error("should not instantiate AST_ObjectIdentity");
    },
}, AST_Symbol);

var AST_Super = DEFNODE("Super", null, {
    $documentation: "The \`super\` symbol",
    _validate: function() {
        if (this.name !== "super") throw new Error('name must be "super"');
    },
}, AST_ObjectIdentity);

var AST_This = DEFNODE("This", null, {
    $documentation: "The \`this\` symbol",
    _validate: function() {
        if (this.TYPE == "This" && this.name !== "this") throw new Error('name must be "this"');
    },
}, AST_ObjectIdentity);

var AST_NewTarget = DEFNODE("NewTarget", null, {
    $documentation: "The \`new.target\` symbol",
    initialize: function() {
        this.name = "new.target";
    },
    _validate: function() {
        if (this.name !== "new.target") throw new Error('name must be "new.target": ' + this.name);
    },
}, AST_This);

var AST_Template = DEFNODE("Template", "expressions strings tag", {
    $documentation: "A template literal, i.e. tag\`str1\${expr1}...strN\${exprN}strN+1\`",
    $propdoc: {
        expressions: "[AST_Node*] the placeholder expressions",
        strings: "[string*] the raw text segments",
        tag: "[AST_Node?] tag function, or null if absent",
    },
    _equals: function(node) {
        return prop_equals(this.tag, node.tag)
            && list_equals(this.strings, node.strings)
            && all_equals(this.expressions, node.expressions);
    },
    walk: function(visitor) {
        var node = this;
        visitor.visit(node, function() {
            if (node.tag) node.tag.walk(visitor);
            node.expressions.forEach(function(expr) {
                expr.walk(visitor);
            });
        });
    },
    _validate: function() {
        if (this.expressions.length + 1 != this.strings.length) {
            throw new Error("malformed template with " + this.expressions.length + " placeholder(s) but " + this.strings.length + " text segment(s)");
        }
        must_be_expressions(this, "expressions");
        this.strings.forEach(function(string) {
            if (typeof string != "string") throw new Error("strings must contain string");
        });
        if (this.tag != null) must_be_expression(this, "tag");
    },
});

var AST_Constant = DEFNODE("Constant", null, {
    $documentation: "Base class for all constants",
    _equals: function(node) {
        return this.value === node.value;
    },
    _validate: function() {
        if (this.TYPE == "Constant") throw new Error("should not instantiate AST_Constant");
    },
});

var AST_String = DEFNODE("String", "quote value", {
    $documentation: "A string literal",
    $propdoc: {
        quote: "[string?] the original quote character",
        value: "[string] the contents of this string",
    },
    _validate: function() {
        if (this.quote != null) {
            if (typeof this.quote != "string") throw new Error("quote must be string");
            if (!/^["']$/.test(this.quote)) throw new Error("invalid quote: " + this.quote);
        }
        if (typeof this.value != "string") throw new Error("value must be string");
    },
}, AST_Constant);

var AST_Number = DEFNODE("Number", "value", {
    $documentation: "A number literal",
    $propdoc: {
        value: "[number] the numeric value",
    },
    _validate: function() {
        if (typeof this.value != "number") throw new Error("value must be number");
        if (!isFinite(this.value)) throw new Error("value must be finite");
        if (this.value < 0) throw new Error("value cannot be negative");
    },
}, AST_Constant);

var AST_BigInt = DEFNODE("BigInt", "value", {
    $documentation: "A BigInt literal",
    $propdoc: {
        value: "[string] the numeric representation",
    },
    _validate: function() {
        if (typeof this.value != "string") throw new Error("value must be string");
        if (this.value[0] == "-") throw new Error("value cannot be negative");
    },
}, AST_Constant);

var AST_RegExp = DEFNODE("RegExp", "value", {
    $documentation: "A regexp literal",
    $propdoc: {
        value: "[RegExp] the actual regexp"
    },
    _equals: function(node) {
        return "" + this.value == "" + node.value;
    },
    _validate: function() {
        if (!(this.value instanceof RegExp)) throw new Error("value must be RegExp");
    },
}, AST_Constant);

var AST_Atom = DEFNODE("Atom", null, {
    $documentation: "Base class for atoms",
    _equals: return_true,
    _validate: function() {
        if (this.TYPE == "Atom") throw new Error("should not instantiate AST_Atom");
    },
}, AST_Constant);

var AST_Null = DEFNODE("Null", null, {
    $documentation: "The \`null\` atom",
    value: null,
}, AST_Atom);

var AST_NaN = DEFNODE("NaN", null, {
    $documentation: "The impossible value",
    value: 0/0,
}, AST_Atom);

var AST_Undefined = DEFNODE("Undefined", null, {
    $documentation: "The \`undefined\` value",
    value: function(){}(),
}, AST_Atom);

var AST_Hole = DEFNODE("Hole", null, {
    $documentation: "A hole in an array",
    value: function(){}(),
}, AST_Atom);

var AST_Infinity = DEFNODE("Infinity", null, {
    $documentation: "The \`Infinity\` value",
    value: 1/0,
}, AST_Atom);

var AST_Boolean = DEFNODE("Boolean", null, {
    $documentation: "Base class for booleans",
    _validate: function() {
        if (this.TYPE == "Boolean") throw new Error("should not instantiate AST_Boolean");
    },
}, AST_Atom);

var AST_False = DEFNODE("False", null, {
    $documentation: "The \`false\` atom",
    value: false,
}, AST_Boolean);

var AST_True = DEFNODE("True", null, {
    $documentation: "The \`true\` atom",
    value: true,
}, AST_Boolean);

/* -----[ TreeWalker ]----- */

function TreeWalker(callback) {
    this.callback = callback;
    this.directives = Object.create(null);
    this.stack = [];
}
TreeWalker.prototype = {
    visit: function(node, descend) {
        this.push(node);
        var done = this.callback(node, descend || noop);
        if (!done && descend) descend();
        this.pop();
    },
    parent: function(n) {
        return this.stack[this.stack.length - 2 - (n || 0)];
    },
    push: function(node) {
        var value;
        if (node instanceof AST_Class) {
            this.directives = Object.create(this.directives);
            value = "use strict";
        } else if (node instanceof AST_Directive) {
            value = node.value;
        } else if (node instanceof AST_Lambda) {
            this.directives = Object.create(this.directives);
        }
        if (value && !this.directives[value]) this.directives[value] = node;
        this.stack.push(node);
    },
    pop: function() {
        var node = this.stack.pop();
        if (node instanceof AST_Class || node instanceof AST_Lambda) {
            this.directives = Object.getPrototypeOf(this.directives);
        }
    },
    self: function() {
        return this.stack[this.stack.length - 1];
    },
    find_parent: function(type) {
        var stack = this.stack;
        for (var i = stack.length - 1; --i >= 0;) {
            var x = stack[i];
            if (x instanceof type) return x;
        }
    },
    has_directive: function(type) {
        var dir = this.directives[type];
        if (dir) return dir;
        var node = this.stack[this.stack.length - 1];
        if (node instanceof AST_Scope) {
            for (var i = 0; i < node.body.length; ++i) {
                var st = node.body[i];
                if (!(st instanceof AST_Directive)) break;
                if (st.value == type) return st;
            }
        }
    },
    loopcontrol_target: function(node) {
        var stack = this.stack;
        if (node.label) for (var i = stack.length; --i >= 0;) {
            var x = stack[i];
            if (x instanceof AST_LabeledStatement && x.label.name == node.label.name)
                return x.body;
        } else for (var i = stack.length; --i >= 0;) {
            var x = stack[i];
            if (x instanceof AST_IterationStatement
                || node instanceof AST_Break && x instanceof AST_Switch)
                return x;
        }
    },
    in_boolean_context: function() {
        for (var drop = true, level = 0, parent, self = this.self(); parent = this.parent(level++); self = parent) {
            if (parent instanceof AST_Binary) switch (parent.operator) {
              case "&&":
              case "||":
                if (parent.left === self) drop = false;
                continue;
              default:
                return false;
            }
            if (parent instanceof AST_Conditional) {
                if (parent.condition === self) return true;
                continue;
            }
            if (parent instanceof AST_DWLoop) return parent.condition === self;
            if (parent instanceof AST_For) return parent.condition === self;
            if (parent instanceof AST_If) return parent.condition === self;
            if (parent instanceof AST_Return) {
                if (parent.in_bool) return true;
                while (parent = this.parent(level++)) {
                    if (parent instanceof AST_Lambda) {
                        if (parent.name) return false;
                        parent = this.parent(level++);
                        if (parent.TYPE != "Call") return false;
                        break;
                    }
                }
            }
            if (parent instanceof AST_Sequence) {
                if (parent.tail_node() === self) continue;
                return drop ? "d" : true;
            }
            if (parent instanceof AST_SimpleStatement) return drop ? "d" : true;
            if (parent instanceof AST_UnaryPrefix) return parent.operator == "!";
            return false;
        }
    }
};
`},858(n){"use strict";n.exports=`/***********************************************************************

  A JavaScript tokenizer / parser / beautifier / compressor.
  https://github.com/mishoo/UglifyJS

  -------------------------------- (C) ---------------------------------

                           Author: Mihai Bazon
                         <mihai.bazon@gmail.com>
                       http://mihai.bazon.net/blog

  Distributed under the BSD license:

    Copyright 2012 (c) Mihai Bazon <mihai.bazon@gmail.com>

    Redistribution and use in source and binary forms, with or without
    modification, are permitted provided that the following conditions
    are met:

        * Redistributions of source code must retain the above
          copyright notice, this list of conditions and the following
          disclaimer.

        * Redistributions in binary form must reproduce the above
          copyright notice, this list of conditions and the following
          disclaimer in the documentation and/or other materials
          provided with the distribution.

    THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDER “AS IS” AND ANY
    EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
    IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
    PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER BE
    LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY,
    OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
    PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
    PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
    THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR
    TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF
    THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
    SUCH DAMAGE.

 ***********************************************************************/

"use strict";

function is_some_comments(comment) {
    // multiline comment
    return comment.type == "comment2" && /@preserve|@license|@cc_on/i.test(comment.value);
}

function OutputStream(options) {
    options = defaults(options, {
        annotations      : false,
        ascii_only       : false,
        beautify         : false,
        braces           : false,
        comments         : false,
        extendscript     : false,
        galio            : false,
        ie               : false,
        indent_level     : 4,
        indent_start     : 0,
        inline_script    : true,
        keep_quoted_props: false,
        max_line_len     : false,
        module           : false,
        preamble         : null,
        preserve_line    : false,
        quote_keys       : false,
        quote_style      : 0,
        semicolons       : true,
        shebang          : true,
        source_map       : null,
        v8               : false,
        webkit           : false,
        width            : 80,
        wrap_iife        : false,
    }, true);

    // Convert comment option to RegExp if necessary and set up comments filter
    var comment_filter = return_false; // Default case, throw all comments away
    if (options.comments) {
        var comments = options.comments;
        if (typeof options.comments === "string" && /^\\/.*\\/[a-zA-Z]*$/.test(options.comments)) {
            var regex_pos = options.comments.lastIndexOf("/");
            comments = new RegExp(
                options.comments.substr(1, regex_pos - 1),
                options.comments.substr(regex_pos + 1)
            );
        }
        if (comments instanceof RegExp) {
            comment_filter = function(comment) {
                return comment.type != "comment5" && comments.test(comment.value);
            };
        } else if (typeof comments === "function") {
            comment_filter = function(comment) {
                return comment.type != "comment5" && comments(this, comment);
            };
        } else if (comments === "some") {
            comment_filter = is_some_comments;
        } else { // NOTE includes "all" option
            comment_filter = return_true;
        }
    }

    function make_indent(value) {
        if (typeof value == "number") return new Array(value + 1).join(" ");
        if (!value) return "";
        if (!/^\\s*$/.test(value)) throw new Error("unsupported indentation: " + JSON.stringify("" + value));
        return value;
    }

    var current_col = 0;
    var current_line = 1;
    var current_indent = make_indent(options.indent_start);
    var full_indent = make_indent(options.indent_level);
    var half_indent = full_indent.length + 1 >> 1;
    var last;
    var line_end = 0;
    var line_fixed = true;
    var mappings = options.source_map && [];
    var mapping_name;
    var mapping_token;
    var might_need_space;
    var might_need_semicolon;
    var need_newline_indented = false;
    var need_space = false;
    var output;
    var stack;
    var stored = "";

    function reset() {
        last = "";
        might_need_space = false;
        might_need_semicolon = false;
        stack = [];
        var str = output;
        output = "";
        return str;
    }

    reset();
    var to_utf8 = options.ascii_only ? function(str, identifier) {
        if (identifier || options.module) str = str.replace(/[\\ud800-\\udbff][\\udc00-\\udfff]/g, function(ch) {
            return "\\\\u{" + (ch.charCodeAt(0) - 0xd7c0 << 10 | ch.charCodeAt(1) - 0xdc00).toString(16) + "}";
        });
        return str.replace(/[\\u0000-\\u001f\\u007f-\\uffff]/g, function(s, i) {
            var code = s.charCodeAt(0).toString(16);
            if (code.length <= 2 && !identifier) {
                switch (s) {
                  case "\\n": return "\\\\n";
                  case "\\r": return "\\\\r";
                  case "\\t": return "\\\\t";
                  case "\\b": return "\\\\b";
                  case "\\f": return "\\\\f";
                  case "\\x0B": return options.ie ? "\\\\x0B" : "\\\\v";
                  case "\\0":
                    return /[0-9]/.test(str.charAt(i+1)) ? "\\\\x00" : "\\\\0";
                }
                while (code.length < 2) code = "0" + code;
                return "\\\\x" + code;
            } else {
                while (code.length < 4) code = "0" + code;
                return "\\\\u" + code;
            }
        });
    } : function(str) {
        var s = "";
        for (var i = 0, j = 0; i < str.length; i++) {
            var code = str.charCodeAt(i);
            if (is_surrogate_pair_head(code)) {
                if (is_surrogate_pair_tail(str.charCodeAt(i + 1))) {
                    i++;
                    continue;
                }
            } else if (!is_surrogate_pair_tail(code)) {
                continue;
            }
            s += str.slice(j, i) + "\\\\u" + code.toString(16);
            j = i + 1;
        }
        return j == 0 ? str : s + str.slice(j);
    };

    function quote_single(str) {
        return "'" + str.replace(/\\x27/g, "\\\\'") + "'";
    }

    function quote_double(str) {
        return '"' + str.replace(/\\x22/g, '\\\\"') + '"';
    }

    var quote_string = [
        null,
        quote_single,
        quote_double,
        function(str, quote) {
            return quote == "'" ? quote_single(str) : quote_double(str);
        },
    ][options.quote_style] || function(str, quote, dq, sq) {
        return dq > sq ? quote_single(str) : quote_double(str);
    };

    function make_string(str, quote) {
        var dq = 0, sq = 0;
        str = str.replace(/[\\\\\\b\\f\\n\\r\\v\\t\\x22\\x27\\u2028\\u2029\\0\\ufeff]/g, function(s, i) {
            switch (s) {
              case '"': ++dq; return '"';
              case "'": ++sq; return "'";
              case "\\\\": return "\\\\\\\\";
              case "\\n": return "\\\\n";
              case "\\r": return "\\\\r";
              case "\\t": return "\\\\t";
              case "\\b": return "\\\\b";
              case "\\f": return "\\\\f";
              case "\\x0B": return options.ie ? "\\\\x0B" : "\\\\v";
              case "\\u2028": return "\\\\u2028";
              case "\\u2029": return "\\\\u2029";
              case "\\ufeff": return "\\\\ufeff";
              case "\\0":
                  return /[0-9]/.test(str.charAt(i+1)) ? "\\\\x00" : "\\\\0";
            }
            return s;
        });
        return quote_string(to_utf8(str), quote, dq, sq);
    }

    /* -----[ beautification/minification ]----- */

    var adjust_mappings = mappings ? function(line, col) {
        mappings.forEach(function(mapping) {
            mapping.line += line;
            mapping.col += col;
        });
    } : noop;

    var flush_mappings = mappings ? function() {
        mappings.forEach(function(mapping) {
            options.source_map.add(
                mapping.token.file,
                mapping.line, mapping.col,
                mapping.token.line, mapping.token.col,
                !mapping.name && mapping.token.type == "name" ? mapping.token.value : mapping.name
            );
        });
        mappings = [];
    } : noop;

    function insert_newlines(count) {
        stored += output.slice(0, line_end);
        output = output.slice(line_end);
        var new_col = output.length;
        adjust_mappings(count, new_col - current_col);
        current_line += count;
        current_col = new_col;
        while (count--) stored += "\\n";
    }

    var fix_line = options.max_line_len ? function(flush) {
        if (line_fixed) {
            if (current_col > options.max_line_len) {
                AST_Node.warn("Output exceeds {max_line_len} characters", options);
            }
            return;
        }
        if (current_col > options.max_line_len) {
            insert_newlines(1);
            line_fixed = true;
        }
        if (line_fixed || flush) flush_mappings();
    } : noop;

    var stat_end_chars = makePredicate("; }");
    var asi_skip_chars = makePredicate("( [ + * / - , . \`");
    var asi_skip_words = makePredicate("in instanceof");

    function require_space(prev, ch, str) {
        return is_identifier_char(prev) && (is_identifier_char(ch) || ch == "\\\\")
            || (ch == "/" && ch == prev)
            || ((ch == "+" || ch == "-") && ch == last)
            || last == "--" && ch == ">"
            || last == "!" && str == "--"
            || prev == "/" && (str == "in" || str == "instanceof");
    }

    var print = options.beautify
        || options.comments
        || options.max_line_len
        || options.preserve_line
        || options.shebang
        || !options.semicolons
        || options.source_map
        || options.width ? function(str) {
        var ch = str.charAt(0);
        if (need_newline_indented && ch) {
            need_newline_indented = false;
            if (ch != "\\n") {
                print("\\n");
                indent();
            }
        }
        if (need_space && ch) {
            need_space = false;
            if (!/[\\s;})]/.test(ch)) {
                space();
            }
        }
        var prev = last.slice(-1);
        if (might_need_semicolon) {
            might_need_semicolon = false;
            if (prev != ";" && !stat_end_chars[ch]) {
                var need_semicolon = asi_skip_chars[ch] || asi_skip_words[str];
                if (need_semicolon || options.semicolons) {
                    output += ";";
                    current_col++;
                    if (!line_fixed) {
                        fix_line();
                        if (line_fixed && !need_semicolon && output == ";") {
                            output = "";
                            current_col = 0;
                        }
                    }
                    if (line_end == output.length - 1) line_end++;
                } else {
                    fix_line();
                    output += "\\n";
                    current_line++;
                    current_col = 0;
                    // reset the semicolon flag, since we didn't print one
                    // now and might still have to later
                    if (/^\\s+$/.test(str)) might_need_semicolon = true;
                }
                if (!options.beautify) might_need_space = false;
            }
        }

        if (might_need_space) {
            if (require_space(prev, ch, str)) {
                output += " ";
                current_col++;
            }
            if (prev != "<" || str != "!") might_need_space = false;
        }

        if (mapping_token) {
            mappings.push({
                token: mapping_token,
                name: mapping_name,
                line: current_line,
                col: current_col,
            });
            mapping_token = false;
            if (line_fixed) flush_mappings();
        }

        output += str;
        var a = str.split(/\\r?\\n/), n = a.length - 1;
        current_line += n;
        current_col += a[0].length;
        if (n > 0) {
            fix_line();
            current_col = a[n].length;
        }
        last = str;
    } : function(str) {
        var ch = str.charAt(0);
        var prev = last.slice(-1);
        if (might_need_semicolon) {
            might_need_semicolon = false;
            if (prev == ":" && ch == "}" || (!ch || ";}".indexOf(ch) < 0) && prev != ";") {
                output += ";";
                might_need_space = false;
            }
        }
        if (might_need_space) {
            if (require_space(prev, ch, str)) output += " ";
            if (prev != "<" || str != "!") might_need_space = false;
        }
        output += str;
        last = str;
    };

    var space = options.beautify ? function() {
        print(" ");
    } : function() {
        might_need_space = true;
    };

    var indent = options.beautify ? function(half) {
        if (need_newline_indented) print("\\n");
        print(half ? current_indent.slice(0, -half_indent) : current_indent);
    } : noop;

    var with_indent = options.beautify ? function(cont) {
        var save_indentation = current_indent;
        current_indent += full_indent;
        cont();
        current_indent = save_indentation;
    } : function(cont) { cont() };

    var may_add_newline = options.max_line_len || options.preserve_line ? function() {
        fix_line();
        line_end = output.length;
        line_fixed = false;
    } : noop;

    var newline = options.beautify ? function() {
        print("\\n");
        line_end = output.length;
    } : may_add_newline;

    var semicolon = options.beautify ? function() {
        print(";");
    } : function() {
        might_need_semicolon = true;
    };

    function force_semicolon() {
        if (might_need_semicolon) print(";");
        print(";");
    }

    function with_block(cont, end) {
        print("{");
        newline();
        with_indent(cont);
        add_mapping(end);
        indent();
        print("}");
    }

    function with_parens(cont) {
        print("(");
        may_add_newline();
        cont();
        may_add_newline();
        print(")");
    }

    function with_square(cont) {
        print("[");
        may_add_newline();
        cont();
        may_add_newline();
        print("]");
    }

    function comma() {
        may_add_newline();
        print(",");
        may_add_newline();
        space();
    }

    function colon() {
        print(":");
        space();
    }

    var add_mapping = mappings ? function(token, name) {
        mapping_token = token;
        mapping_name = name;
    } : noop;

    function get() {
        if (!line_fixed) fix_line(true);
        return stored + output;
    }

    function has_nlb() {
        return /(^|\\n) *$/.test(output);
    }

    function pad_comment(token, force) {
        if (need_newline_indented) return;
        if (token.nlb && (force || !has_nlb())) {
            need_newline_indented = true;
        } else if (force) {
            need_space = true;
        }
    }

    function print_comment(comment) {
        var value = comment.value.replace(/[@#]__PURE__/g, " ");
        if (/^\\s*$/.test(value) && !/^\\s*$/.test(comment.value)) return false;
        if (/comment[134]/.test(comment.type)) {
            print("//" + value);
            need_newline_indented = true;
        } else if (comment.type == "comment2") {
            print("/*" + value + "*/");
        }
        return true;
    }

    function should_merge_comments(node, parent) {
        if (parent instanceof AST_Binary) return parent.left === node;
        if (parent.TYPE == "Call") return parent.expression === node;
        if (parent instanceof AST_Conditional) return parent.condition === node;
        if (parent instanceof AST_Dot) return parent.expression === node;
        if (parent instanceof AST_Exit) return true;
        if (parent instanceof AST_Sequence) return parent.expressions[0] === node;
        if (parent instanceof AST_Sub) return parent.expression === node;
        if (parent instanceof AST_UnaryPostfix) return true;
        if (parent instanceof AST_Yield) return true;
    }

    function prepend_comments(node) {
        var self = this;
        var scan;
        if (node instanceof AST_Exit) {
            scan = node.value;
        } else if (node instanceof AST_Yield) {
            scan = node.expression;
        }
        var comments = dump(node);
        if (!comments) comments = [];

        if (scan) {
            var tw = new TreeWalker(function(node) {
                if (!should_merge_comments(node, tw.parent())) return true;
                var before = dump(node);
                if (before) comments = comments.concat(before);
            });
            tw.push(node);
            scan.walk(tw);
        }

        if (current_line == 1 && current_col == 0) {
            if (comments.length > 0 && options.shebang && comments[0].type == "comment5") {
                print("#!" + comments.shift().value + "\\n");
                indent();
            }
            var preamble = options.preamble;
            if (preamble) print(preamble.replace(/\\r\\n?|\\u2028|\\u2029|(^|\\S)\\s*$/g, "$1\\n"));
        }

        comments = comments.filter(comment_filter, node);
        var printed = false;
        comments.forEach(function(comment, index) {
            pad_comment(comment, index);
            if (print_comment(comment)) printed = true;
        });
        if (printed) pad_comment(node.start, true);

        function dump(node) {
            var token = node.start;
            if (!token) {
                if (!scan) return;
                node.start = token = new AST_Token();
            }
            var comments = token.comments_before;
            if (!comments) {
                if (!scan) return;
                token.comments_before = comments = [];
            }
            if (comments._dumped === self) return;
            comments._dumped = self;
            return comments;
        }
    }

    function append_comments(node, tail) {
        var self = this;
        var token = node.end;
        if (!token) return;
        var comments = token[tail ? "comments_before" : "comments_after"];
        if (!comments || comments._dumped === self) return;
        if (!(node instanceof AST_Statement || all(comments, function(c) {
            return !/comment[134]/.test(c.type);
        }))) return;
        comments._dumped = self;
        comments.filter(comment_filter, node).forEach(function(comment, index) {
            pad_comment(comment, index || !tail);
            print_comment(comment);
        });
    }

    return {
        get             : get,
        reset           : reset,
        indent          : indent,
        should_break    : options.beautify && options.width ? function() {
            return current_col >= options.width;
        } : return_false,
        has_parens      : function() { return last.slice(-1) == "(" },
        newline         : newline,
        print           : print,
        space           : space,
        comma           : comma,
        colon           : colon,
        last            : function() { return last },
        semicolon       : semicolon,
        force_semicolon : force_semicolon,
        to_utf8         : to_utf8,
        print_name      : function(name) { print(to_utf8(name.toString(), true)) },
        print_string    : options.inline_script ? function(str, quote) {
            str = make_string(str, quote).replace(/<\\x2f(script)([>\\/\\t\\n\\f\\r ])/gi, "<\\\\/$1$2");
            print(str.replace(/\\x3c!--/g, "\\\\x3c!--").replace(/--\\x3e/g, "--\\\\x3e"));
        } : function(str, quote) {
            print(make_string(str, quote));
        },
        with_indent     : with_indent,
        with_block      : with_block,
        with_parens     : with_parens,
        with_square     : with_square,
        add_mapping     : add_mapping,
        option          : function(opt) { return options[opt] },
        prepend_comments: options.comments || options.shebang ? prepend_comments : noop,
        append_comments : options.comments ? append_comments : noop,
        push_node       : function(node) { stack.push(node) },
        pop_node        : options.preserve_line ? function() {
            var node = stack.pop();
            if (node.start && node.start.line > current_line) {
                insert_newlines(node.start.line - current_line);
            }
        } : function() {
            stack.pop();
        },
        parent          : function(n) {
            return stack[stack.length - 2 - (n || 0)];
        },
    };
}

/* -----[ code generators ]----- */

(function() {

    /* -----[ utils ]----- */

    function DEFPRINT(nodetype, generator) {
        nodetype.DEFMETHOD("_codegen", generator);
    }

    var use_asm = false;

    AST_Node.DEFMETHOD("print", function(stream, force_parens) {
        var self = this;
        stream.push_node(self);
        if (force_parens || self.needs_parens(stream)) {
            stream.with_parens(doit);
        } else {
            doit();
        }
        stream.pop_node();

        function doit() {
            stream.prepend_comments(self);
            self.add_source_map(stream);
            self._codegen(stream);
            stream.append_comments(self);
        }
    });
    var readonly = OutputStream({
        inline_script: false,
        shebang: false,
        width: false,
    });
    AST_Node.DEFMETHOD("print_to_string", function(options) {
        if (options) {
            var stream = OutputStream(options);
            this.print(stream);
            return stream.get();
        }
        this.print(readonly);
        return readonly.reset();
    });

    /* -----[ PARENTHESES ]----- */

    function PARENS(nodetype, func) {
        nodetype.DEFMETHOD("needs_parens", func);
    }

    PARENS(AST_Node, return_false);

    // a function expression needs parens around it when it's provably
    // the first token to appear in a statement.
    function needs_parens_function(output) {
        var p = output.parent();
        if (!output.has_parens() && first_in_statement(output, false, true)) {
            // export default function() {}
            // export default (function foo() {});
            // export default (function() {})(foo);
            // export default (function() {})\`foo\`;
            // export default (function() {}) ? foo : bar;
            return this.name || !(p instanceof AST_ExportDefault);
        }
        if (output.option("webkit") && p instanceof AST_PropAccess && p.expression === this) return true;
        if (output.option("wrap_iife") && p instanceof AST_Call && p.expression === this) return true;
    }
    PARENS(AST_AsyncFunction, needs_parens_function);
    PARENS(AST_AsyncGeneratorFunction, needs_parens_function);
    PARENS(AST_ClassExpression, needs_parens_function);
    PARENS(AST_Function, needs_parens_function);
    PARENS(AST_GeneratorFunction, needs_parens_function);

    // same goes for an object literal, because otherwise it would be
    // interpreted as a block of code.
    function needs_parens_obj(output) {
        return !output.has_parens() && first_in_statement(output, true);
    }
    PARENS(AST_Object, needs_parens_obj);

    function needs_parens_unary(output) {
        var p = output.parent();
        // (-x) ** y
        if (p instanceof AST_Binary) return p.operator == "**" && p.left === this;
        // (await x)(y)
        // new (await x)
        if (p instanceof AST_Call) return p.expression === this;
        // class extends (x++) {}
        // class x extends (typeof y) {}
        if (p instanceof AST_Class) return true;
        // (x++)[y]
        // (typeof x).y
        // https://github.com/mishoo/UglifyJS/issues/115
        if (p instanceof AST_PropAccess) return p.expression === this;
        // (~x)\`foo\`
        if (p instanceof AST_Template) return p.tag === this;
    }
    PARENS(AST_Await, needs_parens_unary);
    PARENS(AST_Unary, needs_parens_unary);

    PARENS(AST_Sequence, function(output) {
        var p = output.parent();
            // [ 1, (2, 3), 4 ] ---\x3e [ 1, 3, 4 ]
        return p instanceof AST_Array
            // () ---\x3e (foo, bar)
            || is_arrow(p) && p.value === this
            // await (foo, bar)
            || p instanceof AST_Await
            // 1 + (2, 3) + 4 ---\x3e 8
            || p instanceof AST_Binary
            // new (foo, bar) or foo(1, (2, 3), 4)
            || p instanceof AST_Call
            // class extends (foo, bar) {}
            // class foo extends (bar, baz) {}
            || p instanceof AST_Class
            // class { foo = (bar, baz) }
            // class { [(foo, bar)]() {} }
            || p instanceof AST_ClassProperty
            // (false, true) ? (a = 10, b = 20) : (c = 30)
            // ---\x3e 20 (side effect, set a := 10 and b := 20)
            || p instanceof AST_Conditional
            // [ a = (1, 2) ] = [] ---\x3e a == 2
            || p instanceof AST_DefaultValue
            // { [(1, 2)]: foo } = bar
            // { 1: (2, foo) } = bar
            || p instanceof AST_DestructuredKeyVal
            // export default (foo, bar)
            || p instanceof AST_ExportDefault
            // for (foo of (bar, baz));
            || p instanceof AST_ForOf
            // { [(1, 2)]: 3 }[2] ---\x3e 3
            // { foo: (1, 2) }.foo ---\x3e 2
            || p instanceof AST_ObjectProperty
            // (1, {foo:2}).foo or (1, {foo:2})["foo"] ---\x3e 2
            || p instanceof AST_PropAccess && p.expression === this
            // ...(foo, bar, baz)
            || p instanceof AST_Spread
            // (foo, bar)\`baz\`
            || p instanceof AST_Template && p.tag === this
            // !(foo, bar, baz)
            || p instanceof AST_Unary
            // var a = (1, 2), b = a + a; ---\x3e b == 4
            || p instanceof AST_VarDef
            // yield (foo, bar)
            || p instanceof AST_Yield;
    });

    PARENS(AST_Binary, function(output) {
        var p = output.parent();
        // await (foo && bar)
        if (p instanceof AST_Await) return true;
        // this deals with precedence:
        //   3 * (2 + 1)
        //   3 - (2 - 1)
        //   (1 ** 2) ** 3
        if (p instanceof AST_Binary) {
            var po = p.operator, pp = PRECEDENCE[po];
            var so = this.operator, sp = PRECEDENCE[so];
            return pp > sp
                || po == "??" && (so == "&&" || so == "||")
                || (pp == sp && this === p[po == "**" ? "left" : "right"]);
        }
        // (foo && bar)()
        if (p instanceof AST_Call) return p.expression === this;
        // class extends (foo && bar) {}
        // class foo extends (bar || null) {}
        if (p instanceof AST_Class) return true;
        // (foo && bar)["prop"], (foo && bar).prop
        if (p instanceof AST_PropAccess) return p.expression === this;
        // (foo && bar)\`\`
        if (p instanceof AST_Template) return p.tag === this;
        // typeof (foo && bar)
        if (p instanceof AST_Unary) return true;
    });

    function need_chain_parens(node, parent) {
        if (!node.terminal) return false;
        if (!(parent instanceof AST_Call || parent instanceof AST_PropAccess)) return false;
        return parent.expression === node;
    }

    PARENS(AST_PropAccess, function(output) {
        var node = this;
        var p = output.parent();
        // i.e. new (foo().bar)
        //
        // if there's one call into this subtree, then we need
        // parens around it too, otherwise the call will be
        // interpreted as passing the arguments to the upper New
        // expression.
        if (p instanceof AST_New && p.expression === node && root_expr(node).TYPE == "Call") return true;
        // (foo?.bar)()
        // (foo?.bar).baz
        // new (foo?.bar)()
        return need_chain_parens(node, p);
    });

    PARENS(AST_Call, function(output) {
        var node = this;
        var p = output.parent();
        if (p instanceof AST_New) return p.expression === node;
        // https://bugs.webkit.org/show_bug.cgi?id=123506
        if (output.option("webkit")
            && node.expression instanceof AST_Function
            && p instanceof AST_PropAccess
            && p.expression === node) {
            var g = output.parent(1);
            if (g instanceof AST_Assign && g.left === p) return true;
        }
        // (foo?.())()
        // (foo?.()).bar
        // new (foo?.())()
        return need_chain_parens(node, p);
    });

    PARENS(AST_New, function(output) {
        if (need_constructor_parens(this, output)) return false;
        var p = output.parent();
        // (new foo)(bar)
        if (p instanceof AST_Call) return p.expression === this;
        // (new Date).getTime(), (new Date)["getTime"]()
        if (p instanceof AST_PropAccess) return true;
        // (new foo)\`bar\`
        if (p instanceof AST_Template) return p.tag === this;
    });

    PARENS(AST_Number, function(output) {
        if (!output.option("galio")) return false;
        // https://github.com/mishoo/UglifyJS/pull/1009
        var p = output.parent();
        return p instanceof AST_PropAccess && p.expression === this && /^0/.test(make_num(this.value));
    });

    function needs_parens_assign_cond(self, output) {
        var p = output.parent();
        // await (a = foo)
        if (p instanceof AST_Await) return true;
        // 1 + (a = 2) + 3 → 6, side effect setting a = 2
        if (p instanceof AST_Binary) return !(p instanceof AST_Assign);
        // (a = func)() —or— new (a = Object)()
        if (p instanceof AST_Call) return p.expression === self;
        // class extends (a = foo) {}
        // class foo extends (bar ? baz : moo) {}
        if (p instanceof AST_Class) return true;
        // (a = foo) ? bar : baz
        if (p instanceof AST_Conditional) return p.condition === self;
        // (a = foo)["prop"] —or— (a = foo).prop
        if (p instanceof AST_PropAccess) return p.expression === self;
        // (a = foo)\`bar\`
        if (p instanceof AST_Template) return p.tag === self;
        // !(a = false) → true
        if (p instanceof AST_Unary) return true;
    }
    PARENS(AST_Arrow, function(output) {
        return needs_parens_assign_cond(this, output);
    });
    PARENS(AST_Assign, function(output) {
        if (needs_parens_assign_cond(this, output)) return true;
        //  v8 parser bug   ---\x3e     workaround
        // f([1], [a] = []) ---\x3e f([1], ([a] = []))
        if (output.option("v8")) return this.left instanceof AST_Destructured;
        // ({ p: a } = o);
        if (this.left instanceof AST_DestructuredObject) return needs_parens_obj(output);
    });
    PARENS(AST_AsyncArrow, function(output) {
        return needs_parens_assign_cond(this, output);
    });
    PARENS(AST_Conditional, function(output) {
        return needs_parens_assign_cond(this, output)
            // https://github.com/mishoo/UglifyJS/issues/1144
            || output.option("extendscript") && output.parent() instanceof AST_Conditional;
    });
    PARENS(AST_Yield, function(output) {
        return needs_parens_assign_cond(this, output);
    });

    /* -----[ PRINTERS ]----- */

    DEFPRINT(AST_Directive, function(output) {
        var quote = this.quote;
        var value = this.value;
        switch (output.option("quote_style")) {
          case 0:
          case 2:
            if (value.indexOf('"') == -1) quote = '"';
            break;
          case 1:
            if (value.indexOf("'") == -1) quote = "'";
            break;
        }
        output.print(quote + value + quote);
        output.semicolon();
    });
    DEFPRINT(AST_Debugger, function(output) {
        output.print("debugger");
        output.semicolon();
    });

    /* -----[ statements ]----- */

    function display_body(body, is_toplevel, output, allow_directives) {
        var last = body.length - 1;
        var in_directive = allow_directives;
        var was_asm = use_asm;
        body.forEach(function(stmt, i) {
            if (in_directive) {
                if (stmt instanceof AST_Directive) {
                    if (stmt.value == "use asm") use_asm = true;
                } else if (!(stmt instanceof AST_EmptyStatement)) {
                    if (stmt instanceof AST_SimpleStatement && stmt.body instanceof AST_String) {
                        output.force_semicolon();
                    }
                    in_directive = false;
                }
            }
            if (stmt instanceof AST_EmptyStatement) return;
            output.indent();
            stmt.print(output);
            if (i == last && is_toplevel) return;
            output.newline();
            if (is_toplevel) output.newline();
        });
        use_asm = was_asm;
    }

    DEFPRINT(AST_Toplevel, function(output) {
        display_body(this.body, true, output, true);
        output.print("");
    });
    DEFPRINT(AST_LabeledStatement, function(output) {
        this.label.print(output);
        output.colon();
        var body = this.body;
        if (body instanceof AST_EmptyStatement) {
            output.force_semicolon();
        } else {
            body.print(output);
        }
    });
    DEFPRINT(AST_SimpleStatement, function(output) {
        this.body.print(output);
        output.semicolon();
    });
    function print_braced_empty(self, output) {
        output.print("{");
        output.with_indent(function() {
            output.append_comments(self, true);
        });
        output.print("}");
    }
    function print_braced(self, output, allow_directives) {
        if (self.body.length > 0) {
            output.with_block(function() {
                display_body(self.body, false, output, allow_directives);
            }, self.end);
        } else print_braced_empty(self, output);
    }
    DEFPRINT(AST_BlockStatement, function(output) {
        print_braced(this, output);
    });
    DEFPRINT(AST_EmptyStatement, function(output) {
        output.semicolon();
    });
    DEFPRINT(AST_Do, function(output) {
        var self = this;
        output.print("do");
        make_block(self.body, output);
        output.space();
        output.print("while");
        output.space();
        output.with_parens(function() {
            self.condition.print(output);
        });
        output.semicolon();
    });
    DEFPRINT(AST_While, function(output) {
        var self = this;
        output.print("while");
        output.space();
        output.with_parens(function() {
            self.condition.print(output);
        });
        force_statement(self.body, output);
    });
    DEFPRINT(AST_For, function(output) {
        var self = this;
        output.print("for");
        output.space();
        output.with_parens(function() {
            if (self.init) {
                if (self.init instanceof AST_Definitions) {
                    self.init.print(output);
                } else {
                    parenthesize_for_no_in(self.init, output, true);
                }
                output.print(";");
                output.space();
            } else {
                output.print(";");
            }
            if (self.condition) {
                self.condition.print(output);
                output.print(";");
                output.space();
            } else {
                output.print(";");
            }
            if (self.step) {
                self.step.print(output);
            }
        });
        force_statement(self.body, output);
    });
    function print_for_enum(prefix, infix) {
        return function(output) {
            var self = this;
            output.print(prefix);
            output.space();
            output.with_parens(function() {
                self.init.print(output);
                output.space();
                output.print(infix);
                output.space();
                self.object.print(output);
            });
            force_statement(self.body, output);
        };
    }
    DEFPRINT(AST_ForAwaitOf, print_for_enum("for await", "of"));
    DEFPRINT(AST_ForIn, print_for_enum("for", "in"));
    DEFPRINT(AST_ForOf, print_for_enum("for", "of"));
    DEFPRINT(AST_With, function(output) {
        var self = this;
        output.print("with");
        output.space();
        output.with_parens(function() {
            self.expression.print(output);
        });
        force_statement(self.body, output);
    });
    DEFPRINT(AST_ExportDeclaration, function(output) {
        output.print("export");
        output.space();
        this.body.print(output);
    });
    DEFPRINT(AST_ExportDefault, function(output) {
        output.print("export");
        output.space();
        output.print("default");
        output.space();
        var body = this.body;
        body.print(output);
        if (body instanceof AST_ClassExpression) {
            if (!body.name) return;
        }
        if (body instanceof AST_DefClass) return;
        if (body instanceof AST_LambdaDefinition) return;
        if (body instanceof AST_LambdaExpression) {
            if (!body.name && !is_arrow(body)) return;
        }
        output.semicolon();
    });
    function print_alias(alias, output) {
        var value = alias.value;
        if (value == "*" || is_identifier_string(value)) {
            output.print_name(value);
        } else {
            output.print_string(value, alias.quote);
        }
    }
    DEFPRINT(AST_ExportForeign, function(output) {
        var self = this;
        output.print("export");
        output.space();
        var len = self.keys.length;
        if (len == 0) {
            print_braced_empty(self, output);
        } else if (self.keys[0].value == "*") {
            print_entry(0);
        } else output.with_block(function() {
            output.indent();
            print_entry(0);
            for (var i = 1; i < len; i++) {
                output.print(",");
                output.newline();
                output.indent();
                print_entry(i);
            }
            output.newline();
        }, self.end);
        output.space();
        output.print("from");
        output.space();
        self.path.print(output);
        output.semicolon();

        function print_entry(index) {
            var alias = self.aliases[index];
            var key = self.keys[index];
            print_alias(key, output);
            if (alias.value != key.value) {
                output.space();
                output.print("as");
                output.space();
                print_alias(alias, output);
            }
        }
    });
    DEFPRINT(AST_ExportReferences, function(output) {
        var self = this;
        output.print("export");
        output.space();
        print_properties(self, output);
        output.semicolon();
    });
    DEFPRINT(AST_Import, function(output) {
        var self = this;
        output.print("import");
        output.space();
        if (self.default) self.default.print(output);
        if (self.all) {
            if (self.default) output.comma();
            self.all.print(output);
        }
        if (self.properties) {
            if (self.default) output.comma();
            print_properties(self, output);
        }
        if (self.all || self.default || self.properties) {
            output.space();
            output.print("from");
            output.space();
        }
        self.path.print(output);
        output.semicolon();
    });

    /* -----[ functions ]----- */
    function print_funargs(self, output) {
        output.with_parens(function() {
            self.argnames.forEach(function(arg, i) {
                if (i) output.comma();
                arg.print(output);
            });
            if (self.rest) {
                if (self.argnames.length) output.comma();
                output.print("...");
                self.rest.print(output);
            }
        });
    }
    function print_arrow(self, output) {
        var argname = self.argnames.length == 1 && !self.rest && self.argnames[0];
        if (argname instanceof AST_SymbolFunarg && argname.name != "yield") {
            argname.print(output);
        } else {
            print_funargs(self, output);
        }
        output.space();
        output.print("=>");
        output.space();
        if (self.value) {
            self.value.print(output);
        } else {
            print_braced(self, output, true);
        }
    }
    DEFPRINT(AST_Arrow, function(output) {
        print_arrow(this, output);
    });
    DEFPRINT(AST_AsyncArrow, function(output) {
        output.print("async");
        output.space();
        print_arrow(this, output);
    });
    function print_lambda(self, output) {
        if (self.name) {
            output.space();
            self.name.print(output);
        }
        print_funargs(self, output);
        output.space();
        print_braced(self, output, true);
    }
    DEFPRINT(AST_Lambda, function(output) {
        output.print("function");
        print_lambda(this, output);
    });
    function print_async(output) {
        output.print("async");
        output.space();
        output.print("function");
        print_lambda(this, output);
    }
    DEFPRINT(AST_AsyncDefun, print_async);
    DEFPRINT(AST_AsyncFunction, print_async);
    function print_async_generator(output) {
        output.print("async");
        output.space();
        output.print("function*");
        print_lambda(this, output);
    }
    DEFPRINT(AST_AsyncGeneratorDefun, print_async_generator);
    DEFPRINT(AST_AsyncGeneratorFunction, print_async_generator);
    function print_generator(output) {
        output.print("function*");
        print_lambda(this, output);
    }
    DEFPRINT(AST_GeneratorDefun, print_generator);
    DEFPRINT(AST_GeneratorFunction, print_generator);

    /* -----[ classes ]----- */
    DEFPRINT(AST_Class, function(output) {
        var self = this;
        output.print("class");
        if (self.name) {
            output.space();
            self.name.print(output);
        }
        if (self.extends) {
            output.space();
            output.print("extends");
            output.space();
            self.extends.print(output);
        }
        output.space();
        print_properties(self, output, true);
    });
    DEFPRINT(AST_ClassField, function(output) {
        var self = this;
        if (self.static) {
            output.print("static");
            output.space();
        }
        print_property_key(self, output);
        if (self.value) {
            output.space();
            output.print("=");
            output.space();
            self.value.print(output);
        } else switch (self.key) {
          case "get":
          case "set":
          case "static":
            output.force_semicolon();
            return;
        }
        output.semicolon();
    });
    DEFPRINT(AST_ClassGetter, print_accessor("get"));
    DEFPRINT(AST_ClassSetter, print_accessor("set"));
    function print_method(self, output) {
        var fn = self.value;
        if (is_async(fn)) {
            output.print("async");
            output.space();
        }
        if (is_generator(fn)) output.print("*");
        print_property_key(self, output);
        print_lambda(self.value, output);
    }
    DEFPRINT(AST_ClassMethod, function(output) {
        var self = this;
        if (self.static) {
            output.print("static");
            output.space();
        }
        print_method(self, output);
    });
    DEFPRINT(AST_ClassInit, function(output) {
        output.print("static");
        output.space();
        print_braced(this.value, output);
    });

    /* -----[ jumps ]----- */
    function print_jump(kind, prop) {
        return function(output) {
            output.print(kind);
            var target = this[prop];
            if (target) {
                output.space();
                target.print(output);
            }
            output.semicolon();
        };
    }
    DEFPRINT(AST_Return, print_jump("return", "value"));
    DEFPRINT(AST_Throw, print_jump("throw", "value"));
    DEFPRINT(AST_Break, print_jump("break", "label"));
    DEFPRINT(AST_Continue, print_jump("continue", "label"));

    /* -----[ if ]----- */
    function make_then(self, output) {
        var b = self.body;
        if (output.option("braces") && !(b instanceof AST_Const || b instanceof AST_Let)
            || output.option("ie") && b instanceof AST_Do)
            return make_block(b, output);
        // The squeezer replaces "block"-s that contain only a single
        // statement with the statement itself; technically, the AST
        // is correct, but this can create problems when we output an
        // IF having an ELSE clause where the THEN clause ends in an
        // IF *without* an ELSE block (then the outer ELSE would refer
        // to the inner IF).  This function checks for this case and
        // adds the block braces if needed.
        if (!b) return output.force_semicolon();
        while (true) {
            if (b instanceof AST_If) {
                if (!b.alternative) {
                    make_block(self.body, output);
                    return;
                }
                b = b.alternative;
            } else if (b instanceof AST_StatementWithBody) {
                b = b.body;
            } else break;
        }
        force_statement(self.body, output);
    }
    DEFPRINT(AST_If, function(output) {
        var self = this;
        output.print("if");
        output.space();
        output.with_parens(function() {
            self.condition.print(output);
        });
        if (self.alternative) {
            make_then(self, output);
            output.space();
            output.print("else");
            if (self.alternative instanceof AST_If) {
                output.space();
                self.alternative.print(output);
            } else {
                force_statement(self.alternative, output);
            }
        } else {
            force_statement(self.body, output);
        }
    });

    /* -----[ switch ]----- */
    DEFPRINT(AST_Switch, function(output) {
        var self = this;
        output.print("switch");
        output.space();
        output.with_parens(function() {
            self.expression.print(output);
        });
        output.space();
        var last = self.body.length - 1;
        if (last < 0) print_braced_empty(self, output);
        else output.with_block(function() {
            self.body.forEach(function(branch, i) {
                output.indent(true);
                branch.print(output);
                if (i < last && branch.body.length > 0)
                    output.newline();
            });
        }, self.end);
    });
    function print_branch_body(self, output) {
        output.newline();
        self.body.forEach(function(stmt) {
            output.indent();
            stmt.print(output);
            output.newline();
        });
    }
    DEFPRINT(AST_Default, function(output) {
        output.print("default:");
        print_branch_body(this, output);
    });
    DEFPRINT(AST_Case, function(output) {
        var self = this;
        output.print("case");
        output.space();
        self.expression.print(output);
        output.print(":");
        print_branch_body(self, output);
    });

    /* -----[ exceptions ]----- */
    DEFPRINT(AST_Try, function(output) {
        var self = this;
        output.print("try");
        output.space();
        print_braced(self, output);
        if (self.bcatch) {
            output.space();
            self.bcatch.print(output);
        }
        if (self.bfinally) {
            output.space();
            self.bfinally.print(output);
        }
    });
    DEFPRINT(AST_Catch, function(output) {
        var self = this;
        output.print("catch");
        if (self.argname) {
            output.space();
            output.with_parens(function() {
                self.argname.print(output);
            });
        }
        output.space();
        print_braced(self, output);
    });
    DEFPRINT(AST_Finally, function(output) {
        output.print("finally");
        output.space();
        print_braced(this, output);
    });

    function print_definitions(type) {
        return function(output) {
            var self = this;
            output.print(type);
            output.space();
            self.definitions.forEach(function(def, i) {
                if (i) output.comma();
                def.print(output);
            });
            var p = output.parent();
            if (!(p instanceof AST_IterationStatement && p.init === self)) output.semicolon();
        };
    }
    DEFPRINT(AST_Const, print_definitions("const"));
    DEFPRINT(AST_Let, print_definitions("let"));
    DEFPRINT(AST_Var, print_definitions("var"));

    function parenthesize_for_no_in(node, output, no_in) {
        var parens = false;
        // need to take some precautions here:
        //    https://github.com/mishoo/UglifyJS/issues/60
        if (no_in) node.walk(new TreeWalker(function(node) {
            if (parens) return true;
            if (node instanceof AST_Binary && node.operator == "in") return parens = true;
            if (node instanceof AST_Scope && !(is_arrow(node) && node.value)) return true;
        }));
        node.print(output, parens);
    }

    DEFPRINT(AST_VarDef, function(output) {
        var self = this;
        self.name.print(output);
        if (self.value) {
            output.space();
            output.print("=");
            output.space();
            var p = output.parent(1);
            var no_in = p instanceof AST_For || p instanceof AST_ForEnumeration;
            parenthesize_for_no_in(self.value, output, no_in);
        }
    });

    DEFPRINT(AST_DefaultValue, function(output) {
        var self = this;
        self.name.print(output);
        output.space();
        output.print("=");
        output.space();
        self.value.print(output);
    });

    /* -----[ other expressions ]----- */
    function print_annotation(self, output) {
        if (!output.option("annotations")) return;
        if (!self.pure) return;
        var level = 0, parent = self, node;
        do {
            node = parent;
            parent = output.parent(level++);
            if (parent instanceof AST_Call && parent.expression === node) return;
        } while (parent instanceof AST_PropAccess && parent.expression === node);
        output.print("/*@__PURE__*/");
    }
    function print_call_args(self, output) {
        output.with_parens(function() {
            self.args.forEach(function(expr, i) {
                if (i) output.comma();
                expr.print(output);
            });
            output.add_mapping(self.end);
        });
    }
    DEFPRINT(AST_Call, function(output) {
        var self = this;
        print_annotation(self, output);
        self.expression.print(output);
        if (self.optional) output.print("?.");
        print_call_args(self, output);
    });
    DEFPRINT(AST_New, function(output) {
        var self = this;
        print_annotation(self, output);
        output.print("new");
        output.space();
        self.expression.print(output);
        if (need_constructor_parens(self, output)) print_call_args(self, output);
    });
    DEFPRINT(AST_Sequence, function(output) {
        this.expressions.forEach(function(node, index) {
            if (index > 0) {
                output.comma();
                if (output.should_break()) {
                    output.newline();
                    output.indent();
                }
            }
            node.print(output);
        });
    });
    DEFPRINT(AST_Dot, function(output) {
        var self = this;
        var expr = self.expression;
        expr.print(output);
        var prop = self.property;
        if (output.option("ie") && RESERVED_WORDS[prop] || self.quoted && output.option("keep_quoted_props")) {
            if (self.optional) output.print("?.");
            output.with_square(function() {
                output.add_mapping(self.end);
                output.print_string(prop);
            });
        } else {
            if (expr instanceof AST_Number && !/[ex.)]/i.test(output.last())) output.print(".");
            output.print(self.optional ? "?." : ".");
            // the name after dot would be mapped about here.
            output.add_mapping(self.end);
            output.print_name(prop);
        }
    });
    DEFPRINT(AST_Sub, function(output) {
        var self = this;
        self.expression.print(output);
        if (self.optional) output.print("?.");
        output.with_square(function() {
            self.property.print(output);
        });
    });
    DEFPRINT(AST_Spread, function(output) {
        output.print("...");
        this.expression.print(output);
    });
    DEFPRINT(AST_UnaryPrefix, function(output) {
        var op = this.operator;
        var exp = this.expression;
        output.print(op);
        if (/^[a-z]/i.test(op)
            || (/[+-]$/.test(op)
                && exp instanceof AST_UnaryPrefix
                && /^[+-]/.test(exp.operator))) {
            output.space();
        }
        exp.print(output);
    });
    DEFPRINT(AST_UnaryPostfix, function(output) {
        var self = this;
        self.expression.print(output);
        output.add_mapping(self.end);
        output.print(self.operator);
    });
    DEFPRINT(AST_Binary, function(output) {
        var self = this;
        self.left.print(output);
        output.space();
        output.print(self.operator);
        output.space();
        self.right.print(output);
    });
    DEFPRINT(AST_Conditional, function(output) {
        var self = this;
        self.condition.print(output);
        output.space();
        output.print("?");
        output.space();
        self.consequent.print(output);
        output.space();
        output.colon();
        self.alternative.print(output);
    });
    DEFPRINT(AST_Await, function(output) {
        output.print("await");
        output.space();
        this.expression.print(output);
    });
    DEFPRINT(AST_Yield, function(output) {
        output.print(this.nested ? "yield*" : "yield");
        if (this.expression) {
            output.space();
            this.expression.print(output);
        }
    });

    /* -----[ literals ]----- */
    DEFPRINT(AST_Array, function(output) {
        var a = this.elements, len = a.length;
        output.with_square(len > 0 ? function() {
            output.space();
            a.forEach(function(exp, i) {
                if (i) output.comma();
                exp.print(output);
                // If the final element is a hole, we need to make sure it
                // doesn't look like a trailing comma, by inserting an actual
                // trailing comma.
                if (i === len - 1 && exp instanceof AST_Hole)
                  output.comma();
            });
            output.space();
        } : noop);
    });
    DEFPRINT(AST_DestructuredArray, function(output) {
        var a = this.elements, len = a.length, rest = this.rest;
        output.with_square(len || rest ? function() {
            output.space();
            a.forEach(function(exp, i) {
                if (i) output.comma();
                exp.print(output);
            });
            if (rest) {
                if (len) output.comma();
                output.print("...");
                rest.print(output);
            } else if (a[len - 1] instanceof AST_Hole) {
                // If the final element is a hole, we need to make sure it
                // doesn't look like a trailing comma, by inserting an actual
                // trailing comma.
                output.comma();
            }
            output.space();
        } : noop);
    });
    DEFPRINT(AST_DestructuredKeyVal, function(output) {
        var self = this;
        var key = print_property_key(self, output);
        var value = self.value;
        if (key) {
            if (value instanceof AST_DefaultValue) {
                if (value.name instanceof AST_Symbol && key == get_symbol_name(value.name)) {
                    output.space();
                    output.print("=");
                    output.space();
                    value.value.print(output);
                    return;
                }
            } else if (value instanceof AST_Symbol) {
                if (key == get_symbol_name(value)) return;
            }
        }
        output.colon();
        value.print(output);
    });
    DEFPRINT(AST_DestructuredObject, function(output) {
        var self = this;
        var props = self.properties, len = props.length, rest = self.rest;
        if (len || rest) output.with_block(function() {
            props.forEach(function(prop, i) {
                if (i) {
                    output.print(",");
                    output.newline();
                }
                output.indent();
                prop.print(output);
            });
            if (rest) {
                if (len) {
                    output.print(",");
                    output.newline();
                }
                output.indent();
                output.print("...");
                rest.print(output);
            }
            output.newline();
        }, self.end);
        else print_braced_empty(self, output);
    });
    function print_properties(self, output, no_comma) {
        var props = self.properties;
        if (props.length > 0) output.with_block(function() {
            props.forEach(function(prop, i) {
                if (i) {
                    if (!no_comma) output.print(",");
                    output.newline();
                }
                output.indent();
                prop.print(output);
            });
            output.newline();
        }, self.end);
        else print_braced_empty(self, output);
    }
    DEFPRINT(AST_Object, function(output) {
        print_properties(this, output);
    });

    function print_property_key(self, output) {
        var key = self.key;
        if (key instanceof AST_Node) return output.with_square(function() {
            key.print(output);
        });
        var quote = self.start && self.start.quote;
        if (output.option("quote_keys") || quote && output.option("keep_quoted_props")) {
            output.print_string(key, quote);
        } else if ("" + +key == key && key >= 0) {
            output.print(make_num(key));
        } else if (self.private) {
            output.print_name(key);
        } else if (RESERVED_WORDS[key] ? !output.option("ie") : is_identifier_string(key)) {
            output.print_name(key);
            return key;
        } else {
            output.print_string(key, quote);
        }
    }
    DEFPRINT(AST_ObjectKeyVal, function(output) {
        var self = this;
        print_property_key(self, output);
        output.colon();
        self.value.print(output);
    });
    DEFPRINT(AST_ObjectMethod, function(output) {
        print_method(this, output);
    });
    function print_accessor(type) {
        return function(output) {
            var self = this;
            if (self.static) {
                output.print("static");
                output.space();
            }
            output.print(type);
            output.space();
            print_property_key(self, output);
            print_lambda(self.value, output);
        };
    }
    DEFPRINT(AST_ObjectGetter, print_accessor("get"));
    DEFPRINT(AST_ObjectSetter, print_accessor("set"));
    function get_symbol_name(sym) {
        var def = sym.definition();
        return def && def.mangled_name || sym.name;
    }
    DEFPRINT(AST_Symbol, function(output) {
        output.print_name(get_symbol_name(this));
    });
    DEFPRINT(AST_SymbolExport, function(output) {
        var self = this;
        var name = get_symbol_name(self);
        output.print_name(name);
        var alias = self.alias;
        if (alias.value != name) {
            output.space();
            output.print("as");
            output.space();
            print_alias(alias, output);
        }
    });
    DEFPRINT(AST_SymbolImport, function(output) {
        var self = this;
        var name = get_symbol_name(self);
        var key = self.key;
        if (key.value && key.value != name) {
            print_alias(key, output);
            output.space();
            output.print("as");
            output.space();
        }
        output.print_name(name);
    });
    DEFPRINT(AST_Hole, noop);
    DEFPRINT(AST_Template, function(output) {
        var self = this;
        if (self.tag) self.tag.print(output);
        output.print("\`");
        for (var i = 0; i < self.expressions.length; i++) {
            output.print(output.to_utf8(self.strings[i]));
            output.print("\${");
            self.expressions[i].print(output);
            output.print("}");
        }
        output.print(output.to_utf8(self.strings[i]));
        output.print("\`");
    });
    DEFPRINT(AST_BigInt, function(output) {
        output.print(this.value + "n");
    });
    DEFPRINT(AST_Constant, function(output) {
        output.print("" + this.value);
    });
    DEFPRINT(AST_String, function(output) {
        output.print_string(this.value, this.quote);
    });
    DEFPRINT(AST_Number, function(output) {
        var start = this.start;
        if (use_asm && start && start.raw != null) {
            output.print(start.raw);
        } else {
            output.print(make_num(this.value));
        }
    });

    DEFPRINT(AST_RegExp, function(output) {
        var regexp = this.value;
        var str = regexp.toString();
        var end = str.lastIndexOf("/");
        if (regexp.raw_source) {
            str = "/" + regexp.raw_source + str.slice(end);
        } else if (end == 1) {
            str = "/(?:)" + str.slice(end);
        } else if (str.indexOf("/", 1) < end) {
            str = "/" + str.slice(1, end).replace(/\\\\\\\\|[^/]?\\//g, function(match) {
                return match[0] == "\\\\" ? match : match.slice(0, -1) + "\\\\/";
            }) + str.slice(end);
        }
        output.print(output.to_utf8(str).replace(/\\\\(?:\\0(?![0-9])|[^\\0])/g, function(match) {
            switch (match[1]) {
              case "\\n": return "\\\\n";
              case "\\r": return "\\\\r";
              case "\\t": return "\\t";
              case "\\b": return "\\b";
              case "\\f": return "\\f";
              case "\\0": return "\\0";
              case "\\x0B": return "\\v";
              case "\\u2028": return "\\\\u2028";
              case "\\u2029": return "\\\\u2029";
              default: return match;
            }
        }).replace(/[\\n\\r\\u2028\\u2029]/g, function(c) {
            switch (c) {
              case "\\n": return "\\\\n";
              case "\\r": return "\\\\r";
              case "\\u2028": return "\\\\u2028";
              case "\\u2029": return "\\\\u2029";
            }
        }));
    });

    function force_statement(stat, output) {
        if (output.option("braces") && !(stat instanceof AST_Const || stat instanceof AST_Let)) {
            make_block(stat, output);
        } else if (stat instanceof AST_EmptyStatement) {
            output.force_semicolon();
        } else {
            output.space();
            stat.print(output);
        }
    }

    // self should be AST_New.  decide if we want to show parens or not.
    function need_constructor_parens(self, output) {
        // Always print parentheses with arguments
        if (self.args.length > 0) return true;

        return output.option("beautify");
    }

    function best_of(a) {
        var best = a[0], len = best.length;
        for (var i = 1; i < a.length; ++i) {
            if (a[i].length < len) {
                best = a[i];
                len = best.length;
            }
        }
        return best;
    }

    function make_num(num) {
        var str = num.toString(10).replace(/^0\\./, ".").replace("e+", "e");
        var candidates = [ str ];
        if (Math.floor(num) === num) {
            if (num < 0) {
                candidates.push("-0x" + (-num).toString(16).toLowerCase());
            } else {
                candidates.push("0x" + num.toString(16).toLowerCase());
            }
        }
        var match, len, digits;
        if (match = /^\\.0+/.exec(str)) {
            len = match[0].length;
            digits = str.slice(len);
            candidates.push(digits + "e-" + (digits.length + len - 1));
        } else if (match = /[^0]0+$/.exec(str)) {
            len = match[0].length - 1;
            candidates.push(str.slice(0, -len) + "e" + len);
        } else if (match = /^(\\d)\\.(\\d+)e(-?\\d+)$/.exec(str)) {
            candidates.push(match[1] + match[2] + "e" + (match[3] - match[2].length));
        }
        return best_of(candidates);
    }

    function make_block(stmt, output) {
        output.space();
        if (stmt instanceof AST_EmptyStatement) {
            print_braced_empty(stmt, output);
        } else if (stmt instanceof AST_BlockStatement) {
            stmt.print(output);
        } else output.with_block(function() {
            output.indent();
            stmt.print(output);
            output.newline();
        }, stmt.end);
    }

    /* -----[ source map generators ]----- */

    function DEFMAP(nodetype, generator) {
        nodetype.forEach(function(nodetype) {
            nodetype.DEFMETHOD("add_source_map", generator);
        });
    }

    DEFMAP([
        // We could easily add info for ALL nodes, but it seems to me that
        // would be quite wasteful, hence this noop in the base class.
        AST_Node,
        // since the label symbol will mark it
        AST_LabeledStatement,
    ], noop);

    // XXX: I'm not exactly sure if we need it for all of these nodes,
    // or if we should add even more.
    DEFMAP([
        AST_Array,
        AST_Await,
        AST_BlockStatement,
        AST_Catch,
        AST_Constant,
        AST_Debugger,
        AST_Definitions,
        AST_Destructured,
        AST_Directive,
        AST_Finally,
        AST_Jump,
        AST_Lambda,
        AST_New,
        AST_Object,
        AST_Spread,
        AST_StatementWithBody,
        AST_Symbol,
        AST_Switch,
        AST_SwitchBranch,
        AST_Try,
        AST_UnaryPrefix,
        AST_Yield,
    ], function(output) {
        output.add_mapping(this.start);
    });

    DEFMAP([
        AST_ClassProperty,
        AST_DestructuredKeyVal,
        AST_ObjectProperty,
    ], function(output) {
        if (typeof this.key == "string") output.add_mapping(this.start, this.key);
    });
})();
`},0(n){"use strict";n.exports=`/***********************************************************************

  A JavaScript tokenizer / parser / beautifier / compressor.
  https://github.com/mishoo/UglifyJS

  -------------------------------- (C) ---------------------------------

                           Author: Mihai Bazon
                         <mihai.bazon@gmail.com>
                       http://mihai.bazon.net/blog

  Distributed under the BSD license:

    Copyright 2012 (c) Mihai Bazon <mihai.bazon@gmail.com>
    Parser based on parse-js (http://marijn.haverbeke.nl/parse-js/).

    Redistribution and use in source and binary forms, with or without
    modification, are permitted provided that the following conditions
    are met:

        * Redistributions of source code must retain the above
          copyright notice, this list of conditions and the following
          disclaimer.

        * Redistributions in binary form must reproduce the above
          copyright notice, this list of conditions and the following
          disclaimer in the documentation and/or other materials
          provided with the distribution.

    THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDER “AS IS” AND ANY
    EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
    IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
    PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER BE
    LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY,
    OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
    PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
    PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
    THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR
    TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF
    THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
    SUCH DAMAGE.

 ***********************************************************************/

"use strict";

var KEYWORDS = "break case catch class const continue debugger default delete do else extends finally for function if in instanceof new return switch throw try typeof var void while with";
var KEYWORDS_ATOM = "false null true";
var RESERVED_WORDS = [
    "abstract async await boolean byte char double enum export final float goto implements import int interface let long native package private protected public short static super synchronized this throws transient volatile yield",
    KEYWORDS_ATOM,
    KEYWORDS,
].join(" ");
var KEYWORDS_BEFORE_EXPRESSION = "return new delete throw else case";

KEYWORDS = makePredicate(KEYWORDS);
RESERVED_WORDS = makePredicate(RESERVED_WORDS);
KEYWORDS_BEFORE_EXPRESSION = makePredicate(KEYWORDS_BEFORE_EXPRESSION);
KEYWORDS_ATOM = makePredicate(KEYWORDS_ATOM);

var RE_BIN_NUMBER = /^0b([01]+)$/i;
var RE_HEX_NUMBER = /^0x([0-9a-f]+)$/i;
var RE_OCT_NUMBER = /^0o?([0-7]+)$/i;

var OPERATORS = makePredicate([
    "in",
    "instanceof",
    "typeof",
    "new",
    "void",
    "delete",
    "++",
    "--",
    "+",
    "-",
    "!",
    "~",
    "&",
    "|",
    "^",
    "*",
    "/",
    "%",
    "**",
    ">>",
    "<<",
    ">>>",
    "<",
    ">",
    "<=",
    ">=",
    "==",
    "===",
    "!=",
    "!==",
    "?",
    "=",
    "+=",
    "-=",
    "/=",
    "*=",
    "%=",
    "**=",
    ">>=",
    "<<=",
    ">>>=",
    "&=",
    "|=",
    "^=",
    "&&",
    "||",
    "??",
    "&&=",
    "||=",
    "??=",
]);

var NEWLINE_CHARS = "\\n\\r\\u2028\\u2029";
var OPERATOR_CHARS = "+-*&%=<>!?|~^";
var PUNC_OPENERS = "[{(";
var PUNC_SEPARATORS = ",;:";
var PUNC_CLOSERS = ")}]";
var PUNC_AFTER_EXPRESSION = PUNC_SEPARATORS + PUNC_CLOSERS;
var PUNC_BEFORE_EXPRESSION = PUNC_OPENERS + PUNC_SEPARATORS;
var PUNC_CHARS = PUNC_BEFORE_EXPRESSION + "\`" + PUNC_CLOSERS;
var WHITESPACE_CHARS = NEWLINE_CHARS + " \\u00a0\\t\\f\\u000b\\u200b\\u2000\\u2001\\u2002\\u2003\\u2004\\u2005\\u2006\\u2007\\u2008\\u2009\\u200a\\u202f\\u205f\\u3000\\uFEFF";
var NON_IDENTIFIER_CHARS = makePredicate(characters("./'\\"#" + OPERATOR_CHARS + PUNC_CHARS + WHITESPACE_CHARS));

NEWLINE_CHARS = makePredicate(characters(NEWLINE_CHARS));
OPERATOR_CHARS = makePredicate(characters(OPERATOR_CHARS));
PUNC_AFTER_EXPRESSION = makePredicate(characters(PUNC_AFTER_EXPRESSION));
PUNC_BEFORE_EXPRESSION = makePredicate(characters(PUNC_BEFORE_EXPRESSION));
PUNC_CHARS = makePredicate(characters(PUNC_CHARS));
WHITESPACE_CHARS = makePredicate(characters(WHITESPACE_CHARS));

/* -----[ Tokenizer ]----- */

function is_surrogate_pair_head(code) {
    return code >= 0xd800 && code <= 0xdbff;
}

function is_surrogate_pair_tail(code) {
    return code >= 0xdc00 && code <= 0xdfff;
}

function is_digit(code) {
    return code >= 48 && code <= 57;
}

function is_identifier_char(ch) {
    return !NON_IDENTIFIER_CHARS[ch];
}

function is_identifier_string(str) {
    return /^[a-z_$][a-z0-9_$]*$/i.test(str);
}

function decode_escape_sequence(seq) {
    switch (seq[0]) {
      case "b": return "\\b";
      case "f": return "\\f";
      case "n": return "\\n";
      case "r": return "\\r";
      case "t": return "\\t";
      case "u":
        var code;
        if (seq[1] == "{" && seq.slice(-1) == "}") {
            code = seq.slice(2, -1);
        } else if (seq.length == 5) {
            code = seq.slice(1);
        } else {
            return;
        }
        var num = parseInt(code, 16);
        if (num < 0 || isNaN(num)) return;
        if (num < 0x10000) return String.fromCharCode(num);
        if (num > 0x10ffff) return;
        return String.fromCharCode((num >> 10) + 0xd7c0) + String.fromCharCode((num & 0x03ff) + 0xdc00);
      case "v": return "\\u000b";
      case "x":
        if (seq.length != 3) return;
        var num = parseInt(seq.slice(1), 16);
        if (num < 0 || isNaN(num)) return;
        return String.fromCharCode(num);
      case "\\r":
      case "\\n":
        return "";
      default:
        if (seq == "0") return "\\0";
        if (seq[0] >= "0" && seq[0] <= "9") return;
        return seq;
    }
}

function parse_js_number(num) {
    var match;
    if (match = RE_BIN_NUMBER.exec(num)) return parseInt(match[1], 2);
    if (match = RE_HEX_NUMBER.exec(num)) return parseInt(match[1], 16);
    if (match = RE_OCT_NUMBER.exec(num)) return parseInt(match[1], 8);
    var val = parseFloat(num);
    if (val == num) return val;
}

function JS_Parse_Error(message, filename, line, col, pos) {
    this.message = message;
    this.filename = filename;
    this.line = line;
    this.col = col;
    this.pos = pos;
    try {
        throw new SyntaxError(message, filename, line, col);
    } catch (cause) {
        configure_error_stack(this, cause);
    }
}
JS_Parse_Error.prototype = Object.create(SyntaxError.prototype);
JS_Parse_Error.prototype.constructor = JS_Parse_Error;

function js_error(message, filename, line, col, pos) {
    throw new JS_Parse_Error(message, filename, line, col, pos);
}

function is_token(token, type, val) {
    return token.type == type && (val == null || token.value == val);
}

var EX_EOF = {};

function tokenizer($TEXT, filename, html5_comments, shebang) {

    var S = {
        text            : $TEXT,
        filename        : filename,
        pos             : 0,
        tokpos          : 0,
        line            : 1,
        tokline         : 0,
        col             : 0,
        tokcol          : 0,
        newline_before  : false,
        regex_allowed   : false,
        comments_before : [],
        directives      : Object.create(null),
        read_template   : with_eof_error("Unterminated template literal", function(strings) {
            var s = "";
            for (;;) {
                var ch = read();
                switch (ch) {
                  case "\\\\":
                    ch += read();
                    break;
                  case "\`":
                    strings.push(s);
                    return;
                  case "$":
                    if (peek() == "{") {
                        next();
                        strings.push(s);
                        S.regex_allowed = true;
                        return true;
                    }
                }
                s += ch;
            }

            function read() {
                var ch = next(true, true);
                return ch == "\\r" ? "\\n" : ch;
            }
        }),
    };
    var prev_was_dot = false;

    function peek() {
        return S.text.charAt(S.pos);
    }

    function next(signal_eof, in_string) {
        var ch = S.text.charAt(S.pos++);
        if (signal_eof && !ch)
            throw EX_EOF;
        if (NEWLINE_CHARS[ch]) {
            S.col = 0;
            S.line++;
            if (!in_string) S.newline_before = true;
            if (ch == "\\r" && peek() == "\\n") {
                // treat \`\\r\\n\` as \`\\n\`
                S.pos++;
                ch = "\\n";
            }
        } else {
            S.col++;
        }
        return ch;
    }

    function forward(i) {
        while (i-- > 0) next();
    }

    function looking_at(str) {
        return S.text.substr(S.pos, str.length) == str;
    }

    function find_eol() {
        var text = S.text;
        for (var i = S.pos; i < S.text.length; ++i) {
            if (NEWLINE_CHARS[text[i]]) return i;
        }
        return -1;
    }

    function find(what, signal_eof) {
        var pos = S.text.indexOf(what, S.pos);
        if (signal_eof && pos == -1) throw EX_EOF;
        return pos;
    }

    function start_token() {
        S.tokline = S.line;
        S.tokcol = S.col;
        S.tokpos = S.pos;
    }

    function token(type, value, is_comment) {
        S.regex_allowed = type == "operator" && !UNARY_POSTFIX[value]
            || type == "keyword" && KEYWORDS_BEFORE_EXPRESSION[value]
            || type == "punc" && PUNC_BEFORE_EXPRESSION[value];
        if (type == "punc" && value == ".") prev_was_dot = true;
        else if (!is_comment) prev_was_dot = false;
        var ret = {
            type    : type,
            value   : value,
            line    : S.tokline,
            col     : S.tokcol,
            pos     : S.tokpos,
            endline : S.line,
            endcol  : S.col,
            endpos  : S.pos,
            nlb     : S.newline_before,
            file    : filename
        };
        if (/^(?:num|string|regexp)$/i.test(type)) {
            ret.raw = $TEXT.substring(ret.pos, ret.endpos);
        }
        if (!is_comment) {
            ret.comments_before = S.comments_before;
            ret.comments_after = S.comments_before = [];
        }
        S.newline_before = false;
        return new AST_Token(ret);
    }

    function skip_whitespace() {
        while (WHITESPACE_CHARS[peek()])
            next();
    }

    function read_while(pred) {
        var ret = "", ch;
        while ((ch = peek()) && pred(ch, ret)) ret += next();
        return ret;
    }

    function parse_error(err) {
        js_error(err, filename, S.tokline, S.tokcol, S.tokpos);
    }

    function is_octal(num) {
        return /^0[0-7_]+$/.test(num);
    }

    function read_num(prefix) {
        var has_e = false, after_e = false, has_x = false, has_dot = prefix == ".";
        var num = read_while(function(ch, str) {
            switch (ch) {
              case "x": case "X":
                return has_x ? false : (has_x = true);
              case "e": case "E":
                return has_x ? true : has_e ? false : (has_e = after_e = true);
              case "+": case "-":
                return after_e;
              case (after_e = false, "."):
                return has_dot || has_e || has_x || is_octal(str) ? false : (has_dot = true);
            }
            return /[_0-9a-dfo]/i.test(ch);
        });
        if (prefix) num = prefix + num;
        if (is_octal(num)) {
            if (next_token.has_directive("use strict")) parse_error("Legacy octal literals are not allowed in strict mode");
        } else {
            num = num.replace(has_x ? /([1-9a-f]|.0)_(?=[0-9a-f])/gi : /([1-9]|.0)_(?=[0-9])/gi, "$1");
        }
        var valid = parse_js_number(num);
        if (isNaN(valid)) parse_error("Invalid syntax: " + num);
        if (has_dot || has_e || peek() != "n") return token("num", valid);
        next();
        return token("bigint", num.toLowerCase());
    }

    function read_escaped_char(in_string) {
        var seq = next(true, in_string);
        if (seq >= "0" && seq <= "7") return read_octal_escape_sequence(seq);
        if (seq == "u") {
            var ch = next(true, in_string);
            seq += ch;
            if (ch != "{") {
                seq += next(true, in_string) + next(true, in_string) + next(true, in_string);
            } else do {
                ch = next(true, in_string);
                seq += ch;
            } while (ch != "}");
        } else if (seq == "x") {
            seq += next(true, in_string) + next(true, in_string);
        }
        var str = decode_escape_sequence(seq);
        if (typeof str != "string") parse_error("Invalid escape sequence: \\\\" + seq);
        return str;
    }

    function read_octal_escape_sequence(ch) {
        // Read
        var p = peek();
        if (p >= "0" && p <= "7") {
            ch += next(true);
            if (ch[0] <= "3" && (p = peek()) >= "0" && p <= "7")
                ch += next(true);
        }

        // Parse
        if (ch === "0") return "\\0";
        if (ch.length > 0 && next_token.has_directive("use strict"))
            parse_error("Legacy octal escape sequences are not allowed in strict mode");
        return String.fromCharCode(parseInt(ch, 8));
    }

    var read_string = with_eof_error("Unterminated string constant", function(quote_char) {
        var quote = next(), ret = "";
        for (;;) {
            var ch = next(true, true);
            if (ch == "\\\\") ch = read_escaped_char(true);
            else if (NEWLINE_CHARS[ch]) parse_error("Unterminated string constant");
            else if (ch == quote) break;
            ret += ch;
        }
        var tok = token("string", ret);
        tok.quote = quote_char;
        return tok;
    });

    function skip_line_comment(type) {
        var regex_allowed = S.regex_allowed;
        var i = find_eol(), ret;
        if (i == -1) {
            ret = S.text.substr(S.pos);
            S.pos = S.text.length;
        } else {
            ret = S.text.substring(S.pos, i);
            S.pos = i;
        }
        S.col = S.tokcol + (S.pos - S.tokpos);
        S.comments_before.push(token(type, ret, true));
        S.regex_allowed = regex_allowed;
        return next_token;
    }

    var skip_multiline_comment = with_eof_error("Unterminated multiline comment", function() {
        var regex_allowed = S.regex_allowed;
        var i = find("*/", true);
        var text = S.text.substring(S.pos, i).replace(/\\r\\n|\\r|\\u2028|\\u2029/g, "\\n");
        // update stream position
        forward(text.length /* doesn't count \\r\\n as 2 char while S.pos - i does */ + 2);
        S.comments_before.push(token("comment2", text, true));
        S.regex_allowed = regex_allowed;
        return next_token;
    });

    function read_name() {
        var backslash = false, ch, escaped = false, name = peek() == "#" ? next() : "";
        while (ch = peek()) {
            if (!backslash) {
                if (ch == "\\\\") escaped = backslash = true, next();
                else if (is_identifier_char(ch)) name += next();
                else break;
            } else {
                if (ch != "u") parse_error("Expecting UnicodeEscapeSequence -- uXXXX");
                ch = read_escaped_char();
                if (!is_identifier_char(ch)) parse_error("Unicode char: " + ch.charCodeAt(0) + " is not valid in identifier");
                name += ch;
                backslash = false;
            }
        }
        if (KEYWORDS[name] && escaped) {
            var hex = name.charCodeAt(0).toString(16).toUpperCase();
            name = "\\\\u" + "0000".substr(hex.length) + hex + name.slice(1);
        }
        return name;
    }

    var read_regexp = with_eof_error("Unterminated regular expression", function(source) {
        var prev_backslash = false, ch, in_class = false;
        while ((ch = next(true))) if (NEWLINE_CHARS[ch]) {
            parse_error("Unexpected line terminator");
        } else if (prev_backslash) {
            source += "\\\\" + ch;
            prev_backslash = false;
        } else if (ch == "[") {
            in_class = true;
            source += ch;
        } else if (ch == "]" && in_class) {
            in_class = false;
            source += ch;
        } else if (ch == "/" && !in_class) {
            break;
        } else if (ch == "\\\\") {
            prev_backslash = true;
        } else {
            source += ch;
        }
        var mods = read_name();
        try {
            var regexp = new RegExp(source, mods);
            regexp.raw_source = source;
            return token("regexp", regexp);
        } catch (e) {
            parse_error(e.message);
        }
    });

    function read_operator(prefix) {
        function grow(op) {
            if (!peek()) return op;
            var bigger = op + peek();
            if (OPERATORS[bigger]) {
                next();
                return grow(bigger);
            } else {
                return op;
            }
        }
        return token("operator", grow(prefix || next()));
    }

    function handle_slash() {
        next();
        switch (peek()) {
          case "/":
            next();
            return skip_line_comment("comment1");
          case "*":
            next();
            return skip_multiline_comment();
        }
        return S.regex_allowed ? read_regexp("") : read_operator("/");
    }

    function handle_dot() {
        next();
        if (looking_at("..")) return token("operator", "." + next() + next());
        return is_digit(peek().charCodeAt(0)) ? read_num(".") : token("punc", ".");
    }

    function read_word() {
        var word = read_name();
        if (prev_was_dot) return token("name", word);
        return KEYWORDS_ATOM[word] ? token("atom", word)
            : !KEYWORDS[word] ? token("name", word)
            : OPERATORS[word] ? token("operator", word)
            : token("keyword", word);
    }

    function with_eof_error(eof_error, cont) {
        return function(x) {
            try {
                return cont(x);
            } catch (ex) {
                if (ex === EX_EOF) parse_error(eof_error);
                else throw ex;
            }
        };
    }

    function next_token(force_regexp) {
        if (force_regexp != null)
            return read_regexp(force_regexp);
        if (shebang && S.pos == 0 && looking_at("#!")) {
            start_token();
            forward(2);
            skip_line_comment("comment5");
        }
        for (;;) {
            skip_whitespace();
            start_token();
            if (html5_comments) {
                if (looking_at("\x3c!--")) {
                    forward(4);
                    skip_line_comment("comment3");
                    continue;
                }
                if (looking_at("--\x3e") && S.newline_before) {
                    forward(3);
                    skip_line_comment("comment4");
                    continue;
                }
            }
            var ch = peek();
            if (!ch) return token("eof");
            var code = ch.charCodeAt(0);
            switch (code) {
              case 34: case 39: return read_string(ch);
              case 46: return handle_dot();
              case 47:
                var tok = handle_slash();
                if (tok === next_token) continue;
                return tok;
            }
            if (is_digit(code)) return read_num();
            if (PUNC_CHARS[ch]) return token("punc", next());
            if (looking_at("=>")) return token("punc", next() + next());
            if (OPERATOR_CHARS[ch]) return read_operator();
            if (code == 35 || code == 92 || !NON_IDENTIFIER_CHARS[ch]) return read_word();
            break;
        }
        parse_error("Unexpected character '" + ch + "'");
    }

    next_token.context = function(nc) {
        if (nc) S = nc;
        return S;
    };

    next_token.add_directive = function(directive) {
        S.directives[directive] = true;
    }

    next_token.push_directives_stack = function() {
        S.directives = Object.create(S.directives);
    }

    next_token.pop_directives_stack = function() {
        S.directives = Object.getPrototypeOf(S.directives);
    }

    next_token.has_directive = function(directive) {
        return !!S.directives[directive];
    }

    return next_token;
}

/* -----[ Parser (constants) ]----- */

var UNARY_PREFIX = makePredicate("typeof void delete -- ++ ! ~ - +");

var UNARY_POSTFIX = makePredicate("-- ++");

var ASSIGNMENT = makePredicate("= += -= /= *= %= **= >>= <<= >>>= &= |= ^= &&= ||= ??=");

var PRECEDENCE = function(a, ret) {
    for (var i = 0; i < a.length;) {
        var b = a[i++];
        for (var j = 0; j < b.length; j++) {
            ret[b[j]] = i;
        }
    }
    return ret;
}([
    ["??"],
    ["||"],
    ["&&"],
    ["|"],
    ["^"],
    ["&"],
    ["==", "===", "!=", "!=="],
    ["<", ">", "<=", ">=", "in", "instanceof"],
    [">>", "<<", ">>>"],
    ["+", "-"],
    ["*", "/", "%"],
    ["**"],
], {});

var ATOMIC_START_TOKEN = makePredicate("atom bigint num regexp string");

/* -----[ Parser ]----- */

function parse($TEXT, options) {
    options = defaults(options, {
        bare_returns   : false,
        expression     : false,
        filename       : null,
        html5_comments : true,
        module         : false,
        shebang        : true,
        strict         : false,
        toplevel       : null,
    }, true);

    var S = {
        input         : typeof $TEXT == "string"
                        ? tokenizer($TEXT, options.filename, options.html5_comments, options.shebang)
                        : $TEXT,
        in_async      : false,
        in_directives : true,
        in_funarg     : -1,
        in_function   : 0,
        in_generator  : false,
        in_loop       : 0,
        labels        : [],
        peeked        : null,
        prev          : null,
        token         : null,
    };

    S.token = next();

    function is(type, value) {
        return is_token(S.token, type, value);
    }

    function peek() {
        return S.peeked || (S.peeked = S.input());
    }

    function next() {
        S.prev = S.token;
        if (S.peeked) {
            S.token = S.peeked;
            S.peeked = null;
        } else {
            S.token = S.input();
        }
        S.in_directives = S.in_directives && (
            S.token.type == "string" || is("punc", ";")
        );
        return S.token;
    }

    function prev() {
        return S.prev;
    }

    function croak(msg, line, col, pos) {
        var ctx = S.input.context();
        js_error(msg,
                 ctx.filename,
                 line != null ? line : ctx.tokline,
                 col != null ? col : ctx.tokcol,
                 pos != null ? pos : ctx.tokpos);
    }

    function token_error(token, msg) {
        croak(msg, token.line, token.col);
    }

    function token_to_string(type, value) {
        return type + (value === undefined ? "" : " «" + value + "»");
    }

    function unexpected(token) {
        if (token == null) token = S.token;
        token_error(token, "Unexpected token: " + token_to_string(token.type, token.value));
    }

    function expect_token(type, val) {
        if (is(type, val)) return next();
        token_error(S.token, "Unexpected token: " + token_to_string(S.token.type, S.token.value) + ", expected: " + token_to_string(type, val));
    }

    function expect(punc) {
        return expect_token("punc", punc);
    }

    function has_newline_before(token) {
        return token.nlb || !all(token.comments_before, function(comment) {
            return !comment.nlb;
        });
    }

    function can_insert_semicolon() {
        return !options.strict
            && (is("eof") || is("punc", "}") || has_newline_before(S.token));
    }

    function semicolon(optional) {
        if (is("punc", ";")) next();
        else if (!optional && !can_insert_semicolon()) expect(";");
    }

    function parenthesized() {
        expect("(");
        var exp = expression();
        expect(")");
        return exp;
    }

    function embed_tokens(parser) {
        return function() {
            var start = S.token;
            var expr = parser.apply(null, arguments);
            var end = prev();
            expr.start = start;
            expr.end = end;
            return expr;
        };
    }

    function handle_regexp() {
        if (is("operator", "/") || is("operator", "/=")) {
            S.peeked = null;
            S.token = S.input(S.token.value.substr(1)); // force regexp
        }
    }

    var statement = embed_tokens(function(toplevel) {
        handle_regexp();
        switch (S.token.type) {
          case "string":
            var dir = S.in_directives;
            var body = expression();
            if (dir) {
                if (body instanceof AST_String) {
                    var value = body.start.raw.slice(1, -1);
                    S.input.add_directive(value);
                    body.value = value;
                } else {
                    S.in_directives = dir = false;
                }
            }
            semicolon();
            return dir ? new AST_Directive(body) : new AST_SimpleStatement({ body: body });
          case "num":
          case "bigint":
          case "regexp":
          case "operator":
          case "atom":
            return simple_statement();

          case "name":
            switch (S.token.value) {
              case "async":
                if (is_token(peek(), "keyword", "function")) {
                    next();
                    next();
                    if (!is("operator", "*")) return function_(AST_AsyncDefun);
                    next();
                    return function_(AST_AsyncGeneratorDefun);
                }
                break;
              case "await":
                if (S.in_async) return simple_statement();
                break;
              case "export":
                if (!toplevel && options.module !== "") unexpected();
                next();
                return export_();
              case "import":
                var token = peek();
                if (token.type == "punc" && /^[(.]$/.test(token.value)) break;
                if (!toplevel && options.module !== "") unexpected();
                next();
                return import_();
              case "let":
                if (is_vardefs()) {
                    next();
                    var node = let_();
                    semicolon();
                    return node;
                }
                break;
              case "yield":
                if (S.in_generator) return simple_statement();
                break;
            }
            return is_token(peek(), "punc", ":")
                ? labeled_statement()
                : simple_statement();

          case "punc":
            switch (S.token.value) {
              case "{":
                return new AST_BlockStatement({
                    start : S.token,
                    body  : block_(),
                    end   : prev()
                });
              case "[":
              case "(":
              case "\`":
                return simple_statement();
              case ";":
                S.in_directives = false;
                next();
                return new AST_EmptyStatement();
              default:
                unexpected();
            }

          case "keyword":
            switch (S.token.value) {
              case "break":
                next();
                return break_cont(AST_Break);

              case "class":
                next();
                return class_(AST_DefClass);

              case "const":
                next();
                var node = const_();
                semicolon();
                return node;

              case "continue":
                next();
                return break_cont(AST_Continue);

              case "debugger":
                next();
                semicolon();
                return new AST_Debugger();

              case "do":
                next();
                var body = in_loop(statement);
                expect_token("keyword", "while");
                var condition = parenthesized();
                semicolon(true);
                return new AST_Do({
                    body      : body,
                    condition : condition,
                });

              case "while":
                next();
                return new AST_While({
                    condition : parenthesized(),
                    body      : in_loop(statement),
                });

              case "for":
                next();
                return for_();

              case "function":
                next();
                if (!is("operator", "*")) return function_(AST_Defun);
                next();
                return function_(AST_GeneratorDefun);

              case "if":
                next();
                return if_();

              case "return":
                if (S.in_function == 0 && !options.bare_returns)
                    croak("'return' outside of function");
                next();
                var value = null;
                if (is("punc", ";")) {
                    next();
                } else if (!can_insert_semicolon()) {
                    value = expression();
                    semicolon();
                }
                return new AST_Return({ value: value });

              case "switch":
                next();
                return new AST_Switch({
                    expression : parenthesized(),
                    body       : in_loop(switch_body_),
                });

              case "throw":
                next();
                if (has_newline_before(S.token))
                    croak("Illegal newline after 'throw'");
                var value = expression();
                semicolon();
                return new AST_Throw({ value: value });

              case "try":
                next();
                return try_();

              case "var":
                next();
                var node = var_();
                semicolon();
                return node;

              case "with":
                if (S.input.has_directive("use strict")) {
                    croak("Strict mode may not include a with statement");
                }
                next();
                return new AST_With({
                    expression : parenthesized(),
                    body       : statement(),
                });
            }
        }
        unexpected();
    });

    function labeled_statement() {
        var label = as_symbol(AST_Label);
        if (!all(S.labels, function(l) {
            return l.name != label.name;
        })) {
            // ECMA-262, 12.12: An ECMAScript program is considered
            // syntactically incorrect if it contains a
            // LabelledStatement that is enclosed by a
            // LabelledStatement with the same Identifier as label.
            croak("Label " + label.name + " defined twice");
        }
        expect(":");
        S.labels.push(label);
        var stat = statement();
        S.labels.pop();
        if (!(stat instanceof AST_IterationStatement)) {
            // check for \`continue\` that refers to this label.
            // those should be reported as syntax errors.
            // https://github.com/mishoo/UglifyJS/issues/287
            label.references.forEach(function(ref) {
                if (ref instanceof AST_Continue) {
                    token_error(ref.label.start, "Continue label \`" + label.name + "\` must refer to IterationStatement");
                }
            });
        }
        return new AST_LabeledStatement({ body: stat, label: label });
    }

    function simple_statement() {
        var body = expression();
        semicolon();
        return new AST_SimpleStatement({ body: body });
    }

    function break_cont(type) {
        var label = null, ldef;
        if (!can_insert_semicolon()) {
            label = as_symbol(AST_LabelRef, true);
        }
        if (label != null) {
            ldef = find_if(function(l) {
                return l.name == label.name;
            }, S.labels);
            if (!ldef) token_error(label.start, "Undefined label " + label.name);
            label.thedef = ldef;
        } else if (S.in_loop == 0) croak(type.TYPE + " not inside a loop or switch");
        semicolon();
        var stat = new type({ label: label });
        if (ldef) ldef.references.push(stat);
        return stat;
    }

    function has_modifier(name, no_nlb) {
        if (!is("name", name)) return;
        var token = peek();
        if (!token) return;
        if (is_token(token, "operator", "=")) return;
        if (token.type == "punc" && /^[(;}]$/.test(token.value)) return;
        if (no_nlb && has_newline_before(token)) return;
        return next();
    }

    function class_(ctor) {
        var was_async = S.in_async;
        var was_gen = S.in_generator;
        S.input.push_directives_stack();
        S.input.add_directive("use strict");
        var name;
        if (ctor === AST_DefClass) {
            name = as_symbol(AST_SymbolDefClass);
        } else {
            name = as_symbol(AST_SymbolClass, true);
        }
        var parent = null;
        if (is("keyword", "extends")) {
            next();
            handle_regexp();
            parent = expr_atom(true);
        }
        expect("{");
        var props = [];
        while (!is("punc", "}")) {
            if (is("punc", ";")) {
                next();
                continue;
            }
            var start = S.token;
            var fixed = !!has_modifier("static");
            var async = has_modifier("async", true);
            if (is("operator", "*")) {
                next();
                var internal = is("name") && /^#/.test(S.token.value);
                var key = as_property_key();
                var gen_start = S.token;
                var gen = function_(async ? AST_AsyncGeneratorFunction : AST_GeneratorFunction);
                gen.start = gen_start;
                gen.end = prev();
                props.push(new AST_ClassMethod({
                    start: start,
                    static: fixed,
                    private: internal,
                    key: key,
                    value: gen,
                    end: prev(),
                }));
                continue;
            }
            if (fixed && is("punc", "{")) {
                props.push(new AST_ClassInit({
                    start: start,
                    value: new AST_ClassInitBlock({
                        start: start,
                        body: block_(),
                        end: prev(),
                    }),
                    end: prev(),
                }));
                continue;
            }
            var internal = is("name") && /^#/.test(S.token.value);
            var key = as_property_key();
            if (is("punc", "(")) {
                var func_start = S.token;
                var func = function_(async ? AST_AsyncFunction : AST_Function);
                func.start = func_start;
                func.end = prev();
                props.push(new AST_ClassMethod({
                    start: start,
                    static: fixed,
                    private: internal,
                    key: key,
                    value: func,
                    end: prev(),
                }));
                continue;
            }
            if (async) unexpected(async);
            var value = null;
            if (is("operator", "=")) {
                next();
                S.in_async = false;
                S.in_generator = false;
                value = maybe_assign();
                S.in_generator = was_gen;
                S.in_async = was_async;
            } else if (!(is("punc", ";") || is("punc", "}"))) {
                var type = null;
                switch (key) {
                  case "get":
                    type = AST_ClassGetter;
                    break;
                  case "set":
                    type = AST_ClassSetter;
                    break;
                }
                if (type) {
                    props.push(new type({
                        start: start,
                        static: fixed,
                        private: is("name") && /^#/.test(S.token.value),
                        key: as_property_key(),
                        value: create_accessor(),
                        end: prev(),
                    }));
                    continue;
                }
            }
            semicolon();
            props.push(new AST_ClassField({
                start: start,
                static: fixed,
                private: internal,
                key: key,
                value: value,
                end: prev(),
            }));
        }
        next();
        S.input.pop_directives_stack();
        S.in_generator = was_gen;
        S.in_async = was_async;
        return new ctor({
            extends: parent,
            name: name,
            properties: props,
        });
    }

    function for_() {
        var await_token = is("name", "await") && next();
        expect("(");
        var init = null;
        if (await_token || !is("punc", ";")) {
            init = is("keyword", "const")
                ? (next(), const_(true))
                : is("name", "let") && is_vardefs()
                ? (next(), let_(true))
                : is("keyword", "var")
                ? (next(), var_(true))
                : expression(true);
            var ctor;
            if (await_token) {
                expect_token("name", "of");
                ctor = AST_ForAwaitOf;
            } else if (is("operator", "in")) {
                next();
                ctor = AST_ForIn;
            } else if (is("name", "of")) {
                next();
                ctor = AST_ForOf;
            }
            if (ctor) {
                if (init instanceof AST_Definitions) {
                    if (init.definitions.length > 1) {
                        token_error(init.start, "Only one variable declaration allowed in for..in/of loop");
                    }
                    if (ctor !== AST_ForIn && init.definitions[0].value) {
                        token_error(init.definitions[0].value.start, "No initializers allowed in for..of loop");
                    }
                } else if (!(is_assignable(init) || (init = to_destructured(init)) instanceof AST_Destructured)) {
                    token_error(init.start, "Invalid left-hand side in for..in/of loop");
                }
                return for_enum(ctor, init);
            }
        }
        return regular_for(init);
    }

    function regular_for(init) {
        expect(";");
        var test = is("punc", ";") ? null : expression();
        expect(";");
        var step = is("punc", ")") ? null : expression();
        expect(")");
        return new AST_For({
            init      : init,
            condition : test,
            step      : step,
            body      : in_loop(statement)
        });
    }

    function for_enum(ctor, init) {
        handle_regexp();
        var obj = expression();
        expect(")");
        return new ctor({
            init   : init,
            object : obj,
            body   : in_loop(statement)
        });
    }

    function to_funarg(node) {
        if (node instanceof AST_Array) {
            var rest = null;
            if (node.elements[node.elements.length - 1] instanceof AST_Spread) {
                rest = to_funarg(node.elements.pop().expression);
            }
            return new AST_DestructuredArray({
                start: node.start,
                elements: node.elements.map(to_funarg),
                rest: rest,
                end: node.end,
            });
        }
        if (node instanceof AST_Assign) return new AST_DefaultValue({
            start: node.start,
            name: to_funarg(node.left),
            value: node.right,
            end: node.end,
        });
        if (node instanceof AST_DefaultValue) {
            node.name = to_funarg(node.name);
            return node;
        }
        if (node instanceof AST_DestructuredArray) {
            node.elements = node.elements.map(to_funarg);
            if (node.rest) node.rest = to_funarg(node.rest);
            return node;
        }
        if (node instanceof AST_DestructuredObject) {
            node.properties.forEach(function(prop) {
                prop.value = to_funarg(prop.value);
            });
            if (node.rest) node.rest = to_funarg(node.rest);
            return node;
        }
        if (node instanceof AST_Hole) return node;
        if (node instanceof AST_Object) {
            var rest = null;
            if (node.properties[node.properties.length - 1] instanceof AST_Spread) {
                rest = to_funarg(node.properties.pop().expression);
            }
            return new AST_DestructuredObject({
                start: node.start,
                properties: node.properties.map(function(prop) {
                    if (!(prop instanceof AST_ObjectKeyVal)) token_error(prop.start, "Invalid destructuring assignment");
                    return new AST_DestructuredKeyVal({
                        start: prop.start,
                        key: prop.key,
                        value: to_funarg(prop.value),
                        end: prop.end,
                    });
                }),
                rest: rest,
                end: node.end,
            });
        }
        if (node instanceof AST_SymbolFunarg) return node;
        if (node instanceof AST_SymbolRef) return new AST_SymbolFunarg(node);
        if (node instanceof AST_Yield) return new AST_SymbolFunarg({
            start: node.start,
            name: "yield",
            end: node.end,
        });
        token_error(node.start, "Invalid arrow parameter");
    }

    function arrow(exprs, start, async) {
        var was_async = S.in_async;
        var was_gen = S.in_generator;
        S.in_async = async;
        S.in_generator = false;
        var was_funarg = S.in_funarg;
        S.in_funarg = S.in_function;
        var argnames = exprs.map(to_funarg);
        var rest = exprs.rest || null;
        if (rest) rest = to_funarg(rest);
        S.in_funarg = was_funarg;
        expect("=>");
        var body, value;
        var loop = S.in_loop;
        var labels = S.labels;
        ++S.in_function;
        S.input.push_directives_stack();
        S.in_loop = 0;
        S.labels = [];
        if (is("punc", "{")) {
            S.in_directives = true;
            body = block_();
            value = null;
        } else {
            body = [];
            handle_regexp();
            value = maybe_assign();
        }
        var is_strict = S.input.has_directive("use strict");
        S.input.pop_directives_stack();
        --S.in_function;
        S.in_loop = loop;
        S.labels = labels;
        S.in_generator = was_gen;
        S.in_async = was_async;
        var node = new (async ? AST_AsyncArrow : AST_Arrow)({
            start: start,
            argnames: argnames,
            rest: rest,
            body: body,
            value: value,
            end: prev(),
        });
        if (is_strict) node.each_argname(strict_verify_symbol);
        return node;
    }

    var function_ = function(ctor) {
        var was_async = S.in_async;
        var was_gen = S.in_generator;
        var name;
        if (/Defun$/.test(ctor.TYPE)) {
            name = as_symbol(AST_SymbolDefun);
            S.in_async = /^Async/.test(ctor.TYPE);
            S.in_generator = /Generator/.test(ctor.TYPE);
        } else {
            S.in_async = /^Async/.test(ctor.TYPE);
            S.in_generator = /Generator/.test(ctor.TYPE);
            name = as_symbol(AST_SymbolLambda, true);
        }
        if (name && ctor !== AST_Accessor && !(name instanceof AST_SymbolDeclaration))
            unexpected(prev());
        expect("(");
        var was_funarg = S.in_funarg;
        S.in_funarg = S.in_function;
        var argnames = expr_list(")", !options.strict, false, function() {
            return maybe_default(AST_SymbolFunarg);
        });
        S.in_funarg = was_funarg;
        var loop = S.in_loop;
        var labels = S.labels;
        ++S.in_function;
        S.in_directives = true;
        S.input.push_directives_stack();
        S.in_loop = 0;
        S.labels = [];
        var body = block_();
        var is_strict = S.input.has_directive("use strict");
        S.input.pop_directives_stack();
        --S.in_function;
        S.in_loop = loop;
        S.labels = labels;
        S.in_generator = was_gen;
        S.in_async = was_async;
        var node = new ctor({
            name: name,
            argnames: argnames,
            rest: argnames.rest || null,
            body: body,
        });
        if (is_strict) {
            if (name) strict_verify_symbol(name);
            node.each_argname(strict_verify_symbol);
        }
        return node;
    };

    function if_() {
        var cond = parenthesized(), body = statement(), alt = null;
        if (is("keyword", "else")) {
            next();
            alt = statement();
        }
        return new AST_If({
            condition   : cond,
            body        : body,
            alternative : alt,
        });
    }

    function is_alias() {
        return is("name") || is("string") || is_identifier_string(S.token.value);
    }

    function make_string(token) {
        return new AST_String({
            start: token,
            quote: token.quote,
            value: token.value,
            end: token,
        });
    }

    function as_path() {
        var path = S.token;
        expect_token("string");
        semicolon();
        return make_string(path);
    }

    function export_() {
        if (is("operator", "*")) {
            var key = S.token;
            var alias = key;
            next();
            if (is("name", "as")) {
                next();
                if (!is_alias()) expect_token("name");
                alias = S.token;
                next();
            }
            expect_token("name", "from");
            return new AST_ExportForeign({
                aliases: [ make_string(alias) ],
                keys: [ make_string(key) ],
                path: as_path(),
            });
        }
        if (is("punc", "{")) {
            next();
            var aliases = [];
            var keys = [];
            while (is_alias()) {
                var key = S.token;
                next();
                keys.push(key);
                if (is("name", "as")) {
                    next();
                    if (!is_alias()) expect_token("name");
                    aliases.push(S.token);
                    next();
                } else {
                    aliases.push(key);
                }
                if (!is("punc", "}")) expect(",");
            }
            expect("}");
            if (is("name", "from")) {
                next();
                return new AST_ExportForeign({
                    aliases: aliases.map(make_string),
                    keys: keys.map(make_string),
                    path: as_path(),
                });
            }
            semicolon();
            return new AST_ExportReferences({
                properties: keys.map(function(token, index) {
                    if (!is_token(token, "name")) token_error(token, "Name expected");
                    var sym = _make_symbol(AST_SymbolExport, token);
                    sym.alias = make_string(aliases[index]);
                    return sym;
                }),
            });
        }
        if (is("keyword", "default")) {
            next();
            var start = S.token;
            var body = export_default_decl();
            if (body) {
                body.start = start;
                body.end = prev();
            } else {
                handle_regexp();
                body = expression();
                semicolon();
            }
            return new AST_ExportDefault({ body: body });
        }
        return new AST_ExportDeclaration({ body: export_decl() });
    }

    function maybe_named(def, expr) {
        if (expr.name) {
            expr = new def(expr);
            expr.name = new (def === AST_DefClass ? AST_SymbolDefClass : AST_SymbolDefun)(expr.name);
        }
        return expr;
    }

    function export_default_decl() {
        if (is("name", "async")) {
            if (!is_token(peek(), "keyword", "function")) return;
            next();
            next();
            if (!is("operator", "*")) return maybe_named(AST_AsyncDefun, function_(AST_AsyncFunction));
            next();
            return maybe_named(AST_AsyncGeneratorDefun, function_(AST_AsyncGeneratorFunction));
        } else if (is("keyword")) switch (S.token.value) {
          case "class":
            next();
            return maybe_named(AST_DefClass, class_(AST_ClassExpression));
          case "function":
            next();
            if (!is("operator", "*")) return maybe_named(AST_Defun, function_(AST_Function));
            next();
            return maybe_named(AST_GeneratorDefun, function_(AST_GeneratorFunction));
        }
    }

    var export_decl = embed_tokens(function() {
        if (is("name")) switch (S.token.value) {
          case "async":
            next();
            expect_token("keyword", "function");
            if (!is("operator", "*")) return function_(AST_AsyncDefun);
            next();
            return function_(AST_AsyncGeneratorDefun);
          case "let":
            next();
            var node = let_();
            semicolon();
            return node;
        } else if (is("keyword")) switch (S.token.value) {
          case "class":
            next();
            return class_(AST_DefClass);
          case "const":
            next();
            var node = const_();
            semicolon();
            return node;
          case "function":
            next();
            if (!is("operator", "*")) return function_(AST_Defun);
            next();
            return function_(AST_GeneratorDefun);
          case "var":
            next();
            var node = var_();
            semicolon();
            return node;
        }
        unexpected();
    });

    function import_() {
        var all = null;
        var def = as_symbol(AST_SymbolImport, true);
        var props = null;
        var cont;
        if (def) {
            def.key = new AST_String({
                start: def.start,
                value: "",
                end: def.end,
            });
            if (cont = is("punc", ",")) next();
        } else {
            cont = !is("string");
        }
        if (cont) {
            if (is("operator", "*")) {
                var key = S.token;
                next();
                expect_token("name", "as");
                all = as_symbol(AST_SymbolImport);
                all.key = make_string(key);
            } else {
                expect("{");
                props = [];
                while (is_alias()) {
                    var alias;
                    if (is_token(peek(), "name", "as")) {
                        var key = S.token;
                        next();
                        next();
                        alias = as_symbol(AST_SymbolImport);
                        alias.key = make_string(key);
                    } else {
                        alias = as_symbol(AST_SymbolImport);
                        alias.key = new AST_String({
                            start: alias.start,
                            value: alias.name,
                            end: alias.end,
                        });
                    }
                    props.push(alias);
                    if (!is("punc", "}")) expect(",");
                }
                expect("}");
            }
        }
        if (all || def || props) expect_token("name", "from");
        return new AST_Import({
            all: all,
            default: def,
            path: as_path(),
            properties: props,
        });
    }

    function block_() {
        expect("{");
        var a = [];
        while (!is("punc", "}")) {
            if (is("eof")) expect("}");
            a.push(statement());
        }
        next();
        return a;
    }

    function switch_body_() {
        expect("{");
        var a = [], branch, cur, default_branch, tmp;
        while (!is("punc", "}")) {
            if (is("eof")) expect("}");
            if (is("keyword", "case")) {
                if (branch) branch.end = prev();
                cur = [];
                branch = new AST_Case({
                    start      : (tmp = S.token, next(), tmp),
                    expression : expression(),
                    body       : cur
                });
                a.push(branch);
                expect(":");
            } else if (is("keyword", "default")) {
                if (branch) branch.end = prev();
                if (default_branch) croak("More than one default clause in switch statement");
                cur = [];
                branch = new AST_Default({
                    start : (tmp = S.token, next(), expect(":"), tmp),
                    body  : cur
                });
                a.push(branch);
                default_branch = branch;
            } else {
                if (!cur) unexpected();
                cur.push(statement());
            }
        }
        if (branch) branch.end = prev();
        next();
        return a;
    }

    function try_() {
        var body = block_(), bcatch = null, bfinally = null;
        if (is("keyword", "catch")) {
            var start = S.token;
            next();
            var name = null;
            if (is("punc", "(")) {
                next();
                name = maybe_destructured(AST_SymbolCatch);
                expect(")");
            }
            bcatch = new AST_Catch({
                start   : start,
                argname : name,
                body    : block_(),
                end     : prev()
            });
        }
        if (is("keyword", "finally")) {
            var start = S.token;
            next();
            bfinally = new AST_Finally({
                start : start,
                body  : block_(),
                end   : prev()
            });
        }
        if (!bcatch && !bfinally)
            croak("Missing catch/finally blocks");
        return new AST_Try({
            body     : body,
            bcatch   : bcatch,
            bfinally : bfinally
        });
    }

    function vardefs(type, no_in) {
        var a = [];
        for (;;) {
            var start = S.token;
            var name = maybe_destructured(type);
            var value = null;
            if (is("operator", "=")) {
                next();
                value = maybe_assign(no_in);
            } else if (!no_in && (type === AST_SymbolConst || name instanceof AST_Destructured)) {
                croak("Missing initializer in declaration");
            }
            a.push(new AST_VarDef({
                start : start,
                name  : name,
                value : value,
                end   : prev()
            }));
            if (!is("punc", ","))
                break;
            next();
        }
        return a;
    }

    function is_vardefs() {
        var token = peek();
        return is_token(token, "name") || is_token(token, "punc", "[") || is_token(token, "punc", "{");
    }

    var const_ = function(no_in) {
        return new AST_Const({
            start       : prev(),
            definitions : vardefs(AST_SymbolConst, no_in),
            end         : prev()
        });
    };

    var let_ = function(no_in) {
        return new AST_Let({
            start       : prev(),
            definitions : vardefs(AST_SymbolLet, no_in),
            end         : prev()
        });
    };

    var var_ = function(no_in) {
        return new AST_Var({
            start       : prev(),
            definitions : vardefs(AST_SymbolVar, no_in),
            end         : prev()
        });
    };

    var new_ = function(allow_calls) {
        var start = S.token;
        expect_token("operator", "new");
        var call;
        if (is("punc", ".") && is_token(peek(), "name", "target")) {
            next();
            next();
            call = new AST_NewTarget();
        } else {
            var exp = expr_atom(false), args;
            if (is("punc", "(")) {
                next();
                args = expr_list(")", !options.strict);
            } else {
                args = [];
            }
            call = new AST_New({ expression: exp, args: args });
        }
        call.start = start;
        call.end = prev();
        return subscripts(call, allow_calls);
    };

    function as_atom_node() {
        var ret, tok = S.token, value = tok.value;
        switch (tok.type) {
          case "num":
            if (isFinite(value)) {
                ret = new AST_Number({ value: value });
            } else {
                ret = new AST_Infinity();
                if (value < 0) ret = new AST_UnaryPrefix({ operator: "-", expression: ret });
            }
            break;
          case "bigint":
            ret = new AST_BigInt({ value: value });
            break;
          case "string":
            ret = new AST_String({ value: value, quote: tok.quote });
            break;
          case "regexp":
            ret = new AST_RegExp({ value: value });
            break;
          case "atom":
            switch (value) {
              case "false":
                ret = new AST_False();
                break;
              case "true":
                ret = new AST_True();
                break;
              case "null":
                ret = new AST_Null();
                break;
              default:
                unexpected();
            }
            break;
          default:
            unexpected();
        }
        next();
        ret.start = ret.end = tok;
        return ret;
    }

    var expr_atom = function(allow_calls) {
        if (is("operator", "new")) {
            return new_(allow_calls);
        }
        var start = S.token;
        if (is("punc")) {
            switch (start.value) {
              case "\`":
                return subscripts(template(null), allow_calls);
              case "(":
                next();
                if (is("punc", ")")) {
                    next();
                    return arrow([], start);
                }
                var ex = expression(false, true);
                var len = start.comments_before.length;
                [].unshift.apply(ex.start.comments_before, start.comments_before);
                start.comments_before.length = 0;
                start.comments_before = ex.start.comments_before;
                start.comments_before_length = len;
                if (len == 0 && start.comments_before.length > 0) {
                    var comment = start.comments_before[0];
                    if (!comment.nlb) {
                        comment.nlb = start.nlb;
                        start.nlb = false;
                    }
                }
                start.comments_after = ex.start.comments_after;
                ex.start = start;
                expect(")");
                var end = prev();
                end.comments_before = ex.end.comments_before;
                end.comments_after.forEach(function(comment) {
                    ex.end.comments_after.push(comment);
                    if (comment.nlb) S.token.nlb = true;
                });
                end.comments_after.length = 0;
                end.comments_after = ex.end.comments_after;
                ex.end = end;
                if (is("punc", "=>")) return arrow(ex instanceof AST_Sequence ? ex.expressions : [ ex ], start);
                return subscripts(ex, allow_calls);
              case "[":
                return subscripts(array_(), allow_calls);
              case "{":
                return subscripts(object_(), allow_calls);
            }
            unexpected();
        }
        if (is("keyword")) switch (start.value) {
          case "class":
            next();
            var clazz = class_(AST_ClassExpression);
            clazz.start = start;
            clazz.end = prev();
            return subscripts(clazz, allow_calls);
          case "function":
            next();
            var func;
            if (is("operator", "*")) {
                next();
                func = function_(AST_GeneratorFunction);
            } else {
                func = function_(AST_Function);
            }
            func.start = start;
            func.end = prev();
            return subscripts(func, allow_calls);
        }
        if (is("name")) {
            var sym = _make_symbol(AST_SymbolRef, start);
            next();
            if (sym.name == "async") {
                if (is("keyword", "function")) {
                    next();
                    var func;
                    if (is("operator", "*")) {
                        next();
                        func = function_(AST_AsyncGeneratorFunction);
                    } else {
                        func = function_(AST_AsyncFunction);
                    }
                    func.start = start;
                    func.end = prev();
                    return subscripts(func, allow_calls);
                }
                if (is("name") && is_token(peek(), "punc", "=>")) {
                    start = S.token;
                    sym = _make_symbol(AST_SymbolRef, start);
                    next();
                    return arrow([ sym ], start, true);
                }
                if (is("punc", "(")) {
                    var call = subscripts(sym, allow_calls);
                    if (!is("punc", "=>")) return call;
                    var args = call.args;
                    if (args[args.length - 1] instanceof AST_Spread) {
                        args.rest = args.pop().expression;
                    }
                    return arrow(args, start, true);
                }
            }
            return is("punc", "=>") ? arrow([ sym ], start) : subscripts(sym, allow_calls);
        }
        if (ATOMIC_START_TOKEN[S.token.type]) {
            return subscripts(as_atom_node(), allow_calls);
        }
        unexpected();
    };

    function expr_list(closing, allow_trailing_comma, allow_empty, parser) {
        if (!parser) parser = maybe_assign;
        var first = true, a = [];
        while (!is("punc", closing)) {
            if (first) first = false; else expect(",");
            if (allow_trailing_comma && is("punc", closing)) break;
            if (allow_empty && is("punc", ",")) {
                a.push(new AST_Hole({ start: S.token, end: S.token }));
            } else if (!is("operator", "...")) {
                a.push(parser());
            } else if (parser === maybe_assign) {
                a.push(new AST_Spread({
                    start: S.token,
                    expression: (next(), parser()),
                    end: prev(),
                }));
            } else {
                next();
                a.rest = parser();
                if (a.rest instanceof AST_DefaultValue) token_error(a.rest.start, "Invalid rest parameter");
                break;
            }
        }
        expect(closing);
        return a;
    }

    var array_ = embed_tokens(function() {
        expect("[");
        return new AST_Array({
            elements: expr_list("]", !options.strict, true)
        });
    });

    var create_accessor = embed_tokens(function() {
        return function_(AST_Accessor);
    });

    var object_ = embed_tokens(function() {
        expect("{");
        var first = true, a = [];
        while (!is("punc", "}")) {
            if (first) first = false; else expect(",");
            // allow trailing comma
            if (!options.strict && is("punc", "}")) break;
            var start = S.token;
            if (is("operator", "*")) {
                next();
                var key = as_property_key();
                var gen_start = S.token;
                var gen = function_(AST_GeneratorFunction);
                gen.start = gen_start;
                gen.end = prev();
                a.push(new AST_ObjectMethod({
                    start: start,
                    key: key,
                    value: gen,
                    end: prev(),
                }));
                continue;
            }
            if (is("operator", "...")) {
                next();
                a.push(new AST_Spread({
                    start: start,
                    expression: maybe_assign(),
                    end: prev(),
                }));
                continue;
            }
            if (is_token(peek(), "operator", "=")) {
                var name = as_symbol(AST_SymbolRef);
                next();
                a.push(new AST_ObjectKeyVal({
                    start: start,
                    key: start.value,
                    value: new AST_Assign({
                        start: start,
                        left: name,
                        operator: "=",
                        right: maybe_assign(),
                        end: prev(),
                    }),
                    end: prev(),
                }));
                continue;
            }
            if (is_token(peek(), "punc", ",") || is_token(peek(), "punc", "}")) {
                a.push(new AST_ObjectKeyVal({
                    start: start,
                    key: start.value,
                    value: as_symbol(AST_SymbolRef),
                    end: prev(),
                }));
                continue;
            }
            var key = as_property_key();
            if (is("punc", "(")) {
                var func_start = S.token;
                var func = function_(AST_Function);
                func.start = func_start;
                func.end = prev();
                a.push(new AST_ObjectMethod({
                    start: start,
                    key: key,
                    value: func,
                    end: prev(),
                }));
                continue;
            }
            if (is("punc", ":")) {
                next();
                a.push(new AST_ObjectKeyVal({
                    start: start,
                    key: key,
                    value: maybe_assign(),
                    end: prev(),
                }));
                continue;
            }
            if (start.type == "name") switch (key) {
              case "async":
                var is_gen = is("operator", "*") && next();
                key = as_property_key();
                var func_start = S.token;
                var func = function_(is_gen ? AST_AsyncGeneratorFunction : AST_AsyncFunction);
                func.start = func_start;
                func.end = prev();
                a.push(new AST_ObjectMethod({
                    start: start,
                    key: key,
                    value: func,
                    end: prev(),
                }));
                continue;
              case "get":
                a.push(new AST_ObjectGetter({
                    start: start,
                    key: as_property_key(),
                    value: create_accessor(),
                    end: prev(),
                }));
                continue;
              case "set":
                a.push(new AST_ObjectSetter({
                    start: start,
                    key: as_property_key(),
                    value: create_accessor(),
                    end: prev(),
                }));
                continue;
            }
            unexpected();
        }
        next();
        return new AST_Object({ properties: a });
    });

    function as_property_key() {
        var tmp = S.token;
        switch (tmp.type) {
          case "operator":
            if (!KEYWORDS[tmp.value]) unexpected();
          case "num":
          case "string":
          case "name":
          case "keyword":
          case "atom":
            next();
            return "" + tmp.value;
          case "punc":
            expect("[");
            var key = maybe_assign();
            expect("]");
            return key;
          default:
            unexpected();
        }
    }

    function as_name() {
        var name = S.token.value;
        expect_token("name");
        return name;
    }

    function _make_symbol(type, token) {
        var name = token.value;
        switch (name) {
          case "await":
            if (S.in_async) unexpected(token);
            break;
          case "super":
            type = AST_Super;
            break;
          case "this":
            type = AST_This;
            break;
          case "yield":
            if (S.in_generator) unexpected(token);
            break;
        }
        return new type({
            name: "" + name,
            start: token,
            end: token,
        });
    }

    function strict_verify_symbol(sym) {
        if (sym.name == "arguments" || sym.name == "eval" || sym.name == "let")
            token_error(sym.start, "Unexpected " + sym.name + " in strict mode");
    }

    function as_symbol(type, no_error) {
        if (!is("name")) {
            if (!no_error) croak("Name expected");
            return null;
        }
        var sym = _make_symbol(type, S.token);
        if (S.input.has_directive("use strict") && sym instanceof AST_SymbolDeclaration) {
            strict_verify_symbol(sym);
        }
        next();
        return sym;
    }

    function maybe_destructured(type) {
        var start = S.token;
        if (is("punc", "[")) {
            next();
            var elements = expr_list("]", !options.strict, true, function() {
                return maybe_default(type);
            });
            return new AST_DestructuredArray({
                start: start,
                elements: elements,
                rest: elements.rest || null,
                end: prev(),
            });
        }
        if (is("punc", "{")) {
            next();
            var first = true, a = [], rest = null;
            while (!is("punc", "}")) {
                if (first) first = false; else expect(",");
                // allow trailing comma
                if (!options.strict && is("punc", "}")) break;
                var key_start = S.token;
                if (is("punc", "[") || is_token(peek(), "punc", ":")) {
                    var key = as_property_key();
                    expect(":");
                    a.push(new AST_DestructuredKeyVal({
                        start: key_start,
                        key: key,
                        value: maybe_default(type),
                        end: prev(),
                    }));
                    continue;
                }
                if (is("operator", "...")) {
                    next();
                    rest = maybe_destructured(type);
                    break;
                }
                var name = as_symbol(type);
                if (is("operator", "=")) {
                    next();
                    name = new AST_DefaultValue({
                        start: name.start,
                        name: name,
                        value: maybe_assign(),
                        end: prev(),
                    });
                }
                a.push(new AST_DestructuredKeyVal({
                    start: key_start,
                    key: key_start.value,
                    value: name,
                    end: prev(),
                }));
            }
            expect("}");
            return new AST_DestructuredObject({
                start: start,
                properties: a,
                rest: rest,
                end: prev(),
            });
        }
        return as_symbol(type);
    }

    function maybe_default(type) {
        var start = S.token;
        var name = maybe_destructured(type);
        if (!is("operator", "=")) return name;
        next();
        return new AST_DefaultValue({
            start: start,
            name: name,
            value: maybe_assign(),
            end: prev(),
        });
    }

    function template(tag) {
        var start = tag ? tag.start : S.token;
        var read = S.input.context().read_template;
        var strings = [];
        var expressions = [];
        while (read(strings)) {
            next();
            expressions.push(expression());
            if (!is("punc", "}")) unexpected();
        }
        next();
        return new AST_Template({
            start: start,
            expressions: expressions,
            strings: strings,
            tag: tag,
            end: prev(),
        });
    }

    function subscripts(expr, allow_calls) {
        var start = expr.start;
        var optional = null;
        while (true) {
            if (is("operator", "?") && is_token(peek(), "punc", ".")) {
                next();
                next();
                optional = expr;
            }
            if (is("punc", "[")) {
                next();
                var prop = expression();
                expect("]");
                expr = new AST_Sub({
                    start: start,
                    optional: optional === expr,
                    expression: expr,
                    property: prop,
                    end: prev(),
                });
            } else if (allow_calls && is("punc", "(")) {
                next();
                expr = new AST_Call({
                    start: start,
                    optional: optional === expr,
                    expression: expr,
                    args: expr_list(")", !options.strict),
                    end: prev(),
                });
            } else if (optional === expr || is("punc", ".")) {
                if (optional !== expr) next();
                expr = new AST_Dot({
                    start: start,
                    optional: optional === expr,
                    expression: expr,
                    property: as_name(),
                    end: prev(),
                });
            } else if (is("punc", "\`")) {
                if (optional) croak("Invalid template on optional chain");
                expr = template(expr);
            } else {
                break;
            }
        }
        if (optional) expr.terminal = true;
        if (expr instanceof AST_Call && !expr.pure) {
            var start = expr.start;
            var comments = start.comments_before;
            var i = HOP(start, "comments_before_length") ? start.comments_before_length : comments.length;
            while (--i >= 0) {
                if (/[@#]__PURE__/.test(comments[i].value)) {
                    expr.pure = true;
                    break;
                }
            }
        }
        return expr;
    }

    function maybe_unary(no_in) {
        var start = S.token;
        if (S.in_async && is("name", "await")) {
            if (S.in_funarg === S.in_function) croak("Invalid use of await in function argument");
            S.input.context().regex_allowed = true;
            next();
            return new AST_Await({
                start: start,
                expression: maybe_unary(no_in),
                end: prev(),
            });
        }
        if (S.in_generator && is("name", "yield")) {
            if (S.in_funarg === S.in_function) croak("Invalid use of yield in function argument");
            S.input.context().regex_allowed = true;
            next();
            var exp = null;
            var nested = false;
            if (is("operator", "*")) {
                next();
                exp = maybe_assign(no_in);
                nested = true;
            } else if (is("punc") ? !PUNC_AFTER_EXPRESSION[S.token.value] : !can_insert_semicolon()) {
                exp = maybe_assign(no_in);
            }
            return new AST_Yield({
                start: start,
                expression: exp,
                nested: nested,
                end: prev(),
            });
        }
        if (is("operator") && UNARY_PREFIX[start.value]) {
            next();
            handle_regexp();
            var ex = make_unary(AST_UnaryPrefix, start, maybe_unary(no_in));
            ex.start = start;
            ex.end = prev();
            return ex;
        }
        var val = expr_atom(true);
        while (is("operator") && UNARY_POSTFIX[S.token.value] && !has_newline_before(S.token)) {
            val = make_unary(AST_UnaryPostfix, S.token, val);
            val.start = start;
            val.end = S.token;
            next();
        }
        return val;
    }

    function make_unary(ctor, token, expr) {
        var op = token.value;
        switch (op) {
          case "++":
          case "--":
            if (!is_assignable(expr))
                token_error(token, "Invalid use of " + op + " operator");
            break;
          case "delete":
            if (expr instanceof AST_SymbolRef && S.input.has_directive("use strict"))
                token_error(expr.start, "Calling delete on expression not allowed in strict mode");
            break;
        }
        return new ctor({ operator: op, expression: expr });
    }

    var expr_op = function(left, min_precision, no_in) {
        var op = is("operator") ? S.token.value : null;
        if (op == "in" && no_in) op = null;
        var precision = op != null ? PRECEDENCE[op] : null;
        if (precision != null && precision > min_precision) {
            next();
            var right = expr_op(maybe_unary(no_in), op == "**" ? precision - 1 : precision, no_in);
            return expr_op(new AST_Binary({
                start    : left.start,
                left     : left,
                operator : op,
                right    : right,
                end      : right.end,
            }), min_precision, no_in);
        }
        return left;
    };

    function expr_ops(no_in) {
        return expr_op(maybe_unary(no_in), 0, no_in);
    }

    var maybe_conditional = function(no_in) {
        var start = S.token;
        var expr = expr_ops(no_in);
        if (is("operator", "?")) {
            next();
            var yes = maybe_assign();
            expect(":");
            return new AST_Conditional({
                start       : start,
                condition   : expr,
                consequent  : yes,
                alternative : maybe_assign(no_in),
                end         : prev()
            });
        }
        return expr;
    };

    function is_assignable(expr) {
        return expr instanceof AST_PropAccess && !expr.optional || expr instanceof AST_SymbolRef;
    }

    function to_destructured(node) {
        if (node instanceof AST_Array) {
            var rest = null;
            if (node.elements[node.elements.length - 1] instanceof AST_Spread) {
                rest = to_destructured(node.elements.pop().expression);
                if (!(rest instanceof AST_Destructured || is_assignable(rest))) return node;
            }
            var elements = node.elements.map(to_destructured);
            return all(elements, function(node) {
                return node instanceof AST_DefaultValue
                    || node instanceof AST_Destructured
                    || node instanceof AST_Hole
                    || is_assignable(node);
            }) ? new AST_DestructuredArray({
                start: node.start,
                elements: elements,
                rest: rest,
                end: node.end,
            }) : node;
        }
        if (node instanceof AST_Assign) {
            var name = to_destructured(node.left);
            return name instanceof AST_Destructured || is_assignable(name) ? new AST_DefaultValue({
                start: node.start,
                name: name,
                value: node.right,
                end: node.end,
            }) : node;
        }
        if (!(node instanceof AST_Object)) return node;
        var rest = null;
        if (node.properties[node.properties.length - 1] instanceof AST_Spread) {
            rest = to_destructured(node.properties.pop().expression);
            if (!(rest instanceof AST_Destructured || is_assignable(rest))) return node;
        }
        var props = [];
        for (var i = 0; i < node.properties.length; i++) {
            var prop = node.properties[i];
            if (!(prop instanceof AST_ObjectKeyVal)) return node;
            var value = to_destructured(prop.value);
            if (!(value instanceof AST_DefaultValue || value instanceof AST_Destructured || is_assignable(value))) {
                return node;
            }
            props.push(new AST_DestructuredKeyVal({
                start: prop.start,
                key: prop.key,
                value: value,
                end: prop.end,
            }));
        }
        return new AST_DestructuredObject({
            start: node.start,
            properties: props,
            rest: rest,
            end: node.end,
        });
    }

    function maybe_assign(no_in) {
        var start = S.token;
        var left = maybe_conditional(no_in), val = S.token.value;
        if (is("operator") && ASSIGNMENT[val]) {
            if (is_assignable(left) || val == "=" && (left = to_destructured(left)) instanceof AST_Destructured) {
                next();
                return new AST_Assign({
                    start    : start,
                    left     : left,
                    operator : val,
                    right    : maybe_assign(no_in),
                    end      : prev()
                });
            }
            croak("Invalid assignment");
        }
        return left;
    }

    function expression(no_in, maybe_arrow) {
        var start = S.token;
        var exprs = [];
        while (true) {
            if (maybe_arrow && is("operator", "...")) {
                next();
                exprs.rest = maybe_destructured(AST_SymbolFunarg);
                break;
            }
            exprs.push(maybe_assign(no_in));
            if (!is("punc", ",")) break;
            next();
            if (maybe_arrow && is("punc", ")") && is_token(peek(), "punc", "=>")) break;
        }
        return exprs.length == 1 && !exprs.rest ? exprs[0] : new AST_Sequence({
            start: start,
            expressions: exprs,
            end: prev(),
        });
    }

    function in_loop(cont) {
        ++S.in_loop;
        var ret = cont();
        --S.in_loop;
        return ret;
    }

    if (options.expression) {
        handle_regexp();
        var exp = expression();
        expect_token("eof");
        return exp;
    }

    return function() {
        var start = S.token;
        var body = [];
        if (options.module) {
            S.in_async = true;
            S.input.add_directive("use strict");
        }
        S.input.push_directives_stack();
        while (!is("eof"))
            body.push(statement(true));
        S.input.pop_directives_stack();
        var end = prev() || start;
        var toplevel = options.toplevel;
        if (toplevel) {
            toplevel.body = toplevel.body.concat(body);
            toplevel.end = end;
        } else {
            toplevel = new AST_Toplevel({ start: start, body: body, end: end });
        }
        return toplevel;
    }();
}
`},591(n){"use strict";n.exports=`/***********************************************************************

  A JavaScript tokenizer / parser / beautifier / compressor.
  https://github.com/mishoo/UglifyJS

  -------------------------------- (C) ---------------------------------

                           Author: Mihai Bazon
                         <mihai.bazon@gmail.com>
                       http://mihai.bazon.net/blog

  Distributed under the BSD license:

    Copyright 2012 (c) Mihai Bazon <mihai.bazon@gmail.com>

    Redistribution and use in source and binary forms, with or without
    modification, are permitted provided that the following conditions
    are met:

        * Redistributions of source code must retain the above
          copyright notice, this list of conditions and the following
          disclaimer.

        * Redistributions in binary form must reproduce the above
          copyright notice, this list of conditions and the following
          disclaimer in the documentation and/or other materials
          provided with the distribution.

    THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDER “AS IS” AND ANY
    EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
    IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
    PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER BE
    LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY,
    OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
    PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
    PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
    THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR
    TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF
    THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
    SUCH DAMAGE.

 ***********************************************************************/

"use strict";

function SymbolDef(id, scope, orig, init) {
    this._bits = 0;
    this.defun = undefined;
    this.eliminated = 0;
    this.id = id;
    this.init = init;
    this.mangled_name = null;
    this.name = orig.name;
    this.orig = [ orig ];
    this.references = [];
    this.replaced = 0;
    this.safe_ids = undefined;
    this.scope = scope;
}

SymbolDef.prototype = {
    forEach: function(fn) {
        this.orig.forEach(fn);
        this.references.forEach(fn);
    },
    mangle: function(options) {
        if (this.mangled_name) return;
        var cache = this.global && options.cache && options.cache.props;
        if (cache && cache.has(this.name)) {
            this.mangled_name = cache.get(this.name);
        } else if (!this.unmangleable(options)) {
            var def = this.redefined();
            if (def) {
                this.mangled_name = def.mangled_name || def.name;
            } else {
                this.mangled_name = next_mangled_name(this, options);
            }
            if (cache) cache.set(this.name, this.mangled_name);
        }
    },
    redefined: function() {
        var self = this;
        var scope = self.defun;
        if (!scope) return;
        var name = self.name;
        var def = scope.variables.get(name)
            || scope instanceof AST_Toplevel && scope.globals.get(name)
            || self.orig[0] instanceof AST_SymbolConst && find_if(function(def) {
                return def.name == name;
            }, scope.enclosed);
        if (def && def !== self) return def.redefined() || def;
    },
    unmangleable: function(options) {
        if (this.exported) return true;
        if (this.undeclared) return true;
        if (!options.eval && this.scope.pinned()) return true;
        if (options.keep_fargs && is_funarg(this)) return true;
        if (options.keep_fnames) {
            var sym = this.orig[0];
            if (sym instanceof AST_SymbolClass) return true;
            if (sym instanceof AST_SymbolDefClass) return true;
            if (sym instanceof AST_SymbolDefun) return true;
            if (sym instanceof AST_SymbolLambda) return true;
        }
        if (!options.toplevel && this.global) return true;
        return false;
    },
};

DEF_BITPROPS(SymbolDef, [
    "const_redefs",
    "cross_loop",
    "direct_access",
    "exported",
    "global",
    "undeclared",
]);

function is_funarg(def) {
    return def.orig[0] instanceof AST_SymbolFunarg || def.orig[1] instanceof AST_SymbolFunarg;
}

var unary_side_effects = makePredicate("delete ++ --");

function is_lhs(node, parent) {
    if (parent instanceof AST_Assign) return parent.left === node && node;
    if (parent instanceof AST_DefaultValue) return parent.name === node && node;
    if (parent instanceof AST_Destructured) return node;
    if (parent instanceof AST_DestructuredKeyVal) return node;
    if (parent instanceof AST_ForEnumeration) return parent.init === node && node;
    if (parent instanceof AST_Unary) return unary_side_effects[parent.operator] && parent.expression;
}

AST_Toplevel.DEFMETHOD("figure_out_scope", function(options) {
    options = defaults(options, {
        cache: null,
        ie: false,
    });

    // pass 1: setup scope chaining and handle definitions
    var self = this;
    var defun = null;
    var exported = false;
    var next_def_id = 0;
    var scope = self.parent_scope = null;
    var tw = new TreeWalker(function(node, descend) {
        if (node instanceof AST_DefClass) {
            var save_exported = exported;
            exported = tw.parent() instanceof AST_ExportDeclaration;
            node.name.walk(tw);
            exported = save_exported;
            walk_scope(function() {
                if (node.extends) node.extends.walk(tw);
                node.properties.forEach(function(prop) {
                    prop.walk(tw);
                });
            });
            return true;
        }
        if (node instanceof AST_Definitions) {
            var save_exported = exported;
            exported = tw.parent() instanceof AST_ExportDeclaration;
            descend();
            exported = save_exported;
            return true;
        }
        if (node instanceof AST_LambdaDefinition) {
            var save_exported = exported;
            exported = tw.parent() instanceof AST_ExportDeclaration;
            node.name.walk(tw);
            exported = save_exported;
            walk_scope(function() {
                node.argnames.forEach(function(argname) {
                    argname.walk(tw);
                });
                if (node.rest) node.rest.walk(tw);
                walk_body(node, tw);
            });
            return true;
        }
        if (node instanceof AST_Switch) {
            node.expression.walk(tw);
            walk_scope(function() {
                walk_body(node, tw);
            });
            return true;
        }
        if (node instanceof AST_SwitchBranch) {
            node.init_vars(scope);
            descend();
            return true;
        }
        if (node instanceof AST_Try) {
            walk_scope(function() {
                walk_body(node, tw);
            });
            if (node.bcatch) node.bcatch.walk(tw);
            if (node.bfinally) node.bfinally.walk(tw);
            return true;
        }
        if (node instanceof AST_With) {
            var s = scope;
            do {
                s = s.resolve();
                if (s.uses_with) break;
                s.uses_with = true;
            } while (s = s.parent_scope);
            walk_scope(descend);
            return true;
        }
        if (node instanceof AST_BlockScope) {
            walk_scope(descend);
            return true;
        }
        if (node instanceof AST_Symbol) {
            node.scope = scope;
        }
        if (node instanceof AST_Label) {
            node.thedef = node;
            node.references = [];
        }
        if (node instanceof AST_SymbolCatch) {
            scope.def_variable(node).defun = defun;
        } else if (node instanceof AST_SymbolConst) {
            var def = scope.def_variable(node);
            def.defun = defun;
            if (exported) def.exported = true;
        } else if (node instanceof AST_SymbolDefun) {
            var def = defun.def_function(node, tw.parent());
            if (exported) def.exported = true;
        } else if (node instanceof AST_SymbolFunarg) {
            defun.def_variable(node);
        } else if (node instanceof AST_SymbolLambda) {
            var def = defun.def_function(node, node.name == "arguments" ? undefined : defun);
            if (options.ie && node.name != "arguments") def.defun = defun.parent_scope.resolve();
        } else if (node instanceof AST_SymbolLet) {
            var def = scope.def_variable(node);
            if (exported) def.exported = true;
        } else if (node instanceof AST_SymbolVar) {
            var def = defun.def_variable(node, node instanceof AST_SymbolImport ? undefined : null);
            if (exported) def.exported = true;
        }

        function walk_scope(descend) {
            node.init_vars(scope);
            var save_defun = defun;
            var save_scope = scope;
            if (node instanceof AST_Scope) defun = node;
            scope = node;
            descend();
            scope = save_scope;
            defun = save_defun;
        }
    });
    self.make_def = function(orig, init) {
        return new SymbolDef(++next_def_id, this, orig, init);
    };
    self.walk(tw);

    // pass 2: find back references and eval
    self.globals = new Dictionary();
    var in_arg = [];
    var tw = new TreeWalker(function(node) {
        if (node instanceof AST_Catch) {
            if (!(node.argname instanceof AST_Destructured)) return;
            in_arg.push(node);
            node.argname.walk(tw);
            in_arg.pop();
            walk_body(node, tw);
            return true;
        }
        if (node instanceof AST_Lambda) {
            in_arg.push(node);
            if (node.name) node.name.walk(tw);
            node.argnames.forEach(function(argname) {
                argname.walk(tw);
            });
            if (node.rest) node.rest.walk(tw);
            in_arg.pop();
            walk_lambda(node, tw);
            return true;
        }
        if (node instanceof AST_LoopControl) {
            if (node.label) node.label.thedef.references.push(node);
            return true;
        }
        if (node instanceof AST_SymbolDeclaration) {
            var def = node.definition();
            def.preinit = def.references.length;
            if (node instanceof AST_SymbolCatch) {
                // ensure mangling works if \`catch\` reuses a scope variable
                var redef = def.redefined();
                if (redef) for (var s = node.scope; s; s = s.parent_scope) {
                    if (!push_uniq(s.enclosed, redef)) break;
                    if (s === redef.scope) break;
                }
            } else if (node instanceof AST_SymbolConst) {
                // ensure compression works if \`const\` reuses a scope variable
                var redef = def.redefined();
                if (redef) redef.const_redefs = true;
            } else if (def.scope !== node.scope && (node instanceof AST_SymbolDefun
                || node instanceof AST_SymbolFunarg
                || node instanceof AST_SymbolVar)) {
                node.mark_enclosed(options);
                var redef = node.scope.find_variable(node.name);
                if (node.thedef !== redef) {
                    node.thedef = redef;
                    redef.orig.push(node);
                    node.mark_enclosed(options);
                }
            }
            if (node.name != "arguments") return true;
            var parent = node instanceof AST_SymbolVar && tw.parent();
            if (parent instanceof AST_VarDef && !parent.value) return true;
            var sym = node.scope.resolve().find_variable("arguments");
            if (sym && is_arguments(sym)) sym.scope.uses_arguments = 3;
            return true;
        }
        if (node instanceof AST_SymbolRef) {
            var name = node.name;
            var sym = node.scope.find_variable(name);
            for (var i = in_arg.length; i > 0 && sym;) {
                i = in_arg.lastIndexOf(sym.scope, i - 1);
                if (i < 0) break;
                var decl = sym.orig[0];
                if (decl instanceof AST_SymbolCatch
                    || decl instanceof AST_SymbolFunarg
                    || decl instanceof AST_SymbolLambda) {
                    node.in_arg = true;
                    break;
                }
                sym = sym.scope.parent_scope.find_variable(name);
            }
            if (!sym) {
                sym = self.def_global(node);
            } else if (name == "arguments" && is_arguments(sym)) {
                var parent = tw.parent();
                if (is_lhs(node, parent)) {
                    sym.scope.uses_arguments = 3;
                } else if (sym.scope.uses_arguments < 2
                    && !(parent instanceof AST_PropAccess && parent.expression === node)) {
                    sym.scope.uses_arguments = 2;
                } else if (!sym.scope.uses_arguments) {
                    sym.scope.uses_arguments = true;
                }
            }
            if (name == "eval") {
                var parent = tw.parent();
                if (parent.TYPE == "Call" && parent.expression === node) {
                    var s = node.scope;
                    do {
                        s = s.resolve();
                        if (s.uses_eval) break;
                        s.uses_eval = true;
                    } while (s = s.parent_scope);
                } else if (sym.undeclared) {
                    self.uses_eval = true;
                }
            }
            if (sym.init instanceof AST_LambdaDefinition && sym.scope !== sym.init.name.scope) {
                var scope = node.scope;
                do {
                    if (scope === sym.init.name.scope) break;
                } while (scope = scope.parent_scope);
                if (!scope) sym.init = undefined;
            }
            node.thedef = sym;
            node.reference(options);
            return true;
        }
    });
    self.walk(tw);

    // pass 3: fix up any scoping issue with IE8
    if (options.ie) self.walk(new TreeWalker(function(node) {
        if (node instanceof AST_SymbolCatch) {
            var def = node.thedef;
            var scope = def.defun;
            if (def.name != "arguments" && scope.name instanceof AST_SymbolLambda && scope.name.name == def.name) {
                scope = scope.parent_scope.resolve();
            }
            redefine(node, scope);
            return true;
        }
        if (node instanceof AST_SymbolLambda) {
            var def = node.thedef;
            if (!redefine(node, node.scope.parent_scope.resolve())) {
                def.defun = undefined;
            } else if (typeof node.thedef.init !== "undefined") {
                node.thedef.init = false;
            } else if (def.init) {
                node.thedef.init = def.init;
            }
            return true;
        }
    }));

    function is_arguments(sym) {
        return sym.orig[0] instanceof AST_SymbolFunarg
            && !(sym.orig[1] instanceof AST_SymbolFunarg || sym.orig[2] instanceof AST_SymbolFunarg)
            && !is_arrow(sym.scope);
    }

    function redefine(node, scope) {
        var name = node.name;
        var old_def = node.thedef;
        if (!all(old_def.orig, function(sym) {
            return !(sym instanceof AST_SymbolConst || sym instanceof AST_SymbolLet);
        })) return false;
        var new_def = scope.find_variable(name);
        if (new_def) {
            var redef = new_def.redefined();
            if (redef) new_def = redef;
        } else {
            new_def = self.globals.get(name);
        }
        if (new_def) {
            new_def.orig.push(node);
        } else {
            new_def = scope.def_variable(node);
        }
        if (new_def.undeclared) self.variables.set(name, new_def);
        if (name == "arguments" && is_arguments(old_def) && node instanceof AST_SymbolLambda) return true;
        old_def.defun = new_def.scope;
        old_def.forEach(function(node) {
            node.redef = old_def;
            node.thedef = new_def;
            node.reference(options);
        });
        return true;
    }
});

AST_Toplevel.DEFMETHOD("def_global", function(node) {
    var globals = this.globals, name = node.name;
    if (globals.has(name)) {
        return globals.get(name);
    } else {
        var g = this.make_def(node);
        g.undeclared = true;
        g.global = true;
        globals.set(name, g);
        return g;
    }
});

function init_block_vars(scope, parent, orig) {
    // variables from this or outer scope(s) that are referenced from this or inner scopes
    scope.enclosed = orig ? orig.enclosed.slice() : [];
    // map name to AST_SymbolDefun (functions defined in this scope)
    scope.functions = orig ? orig.functions.clone() : new Dictionary();
    // map name to AST_SymbolVar (variables defined in this scope; includes functions)
    scope.variables = orig ? orig.variables.clone() : new Dictionary();
    if (!parent) return;
    // top-level tracking of SymbolDef instances
    scope.make_def = parent.make_def;
    // the parent scope (null if this is the top level)
    scope.parent_scope = parent;
}

function init_scope_vars(scope, parent, orig) {
    init_block_vars(scope, parent, orig);
    // will be set to true if this or nested scope uses the global \`eval\`
    scope.uses_eval = false;
    // will be set to true if this or some nested scope uses the \`with\` statement
    scope.uses_with = false;
}

AST_BlockScope.DEFMETHOD("init_vars", function(parent, orig) {
    init_block_vars(this, parent, orig);
});
AST_Scope.DEFMETHOD("init_vars", function(parent, orig) {
    init_scope_vars(this, parent, orig);
});
AST_Arrow.DEFMETHOD("init_vars", function(parent, orig) {
    init_scope_vars(this, parent, orig);
    return this;
});
AST_AsyncArrow.DEFMETHOD("init_vars", function(parent, orig) {
    init_scope_vars(this, parent, orig);
});
AST_Lambda.DEFMETHOD("init_vars", function(parent, orig) {
    init_scope_vars(this, parent, orig);
    this.uses_arguments = false;
    this.def_variable(new AST_SymbolFunarg({
        name: "arguments",
        scope: this,
        start: this.start,
        end: this.end,
    }));
    return this;
});

AST_Symbol.DEFMETHOD("mark_enclosed", function(options) {
    var def = this.definition();
    for (var s = this.scope; s; s = s.parent_scope) {
        if (!push_uniq(s.enclosed, def)) break;
        if (!options) {
            s._var_names = undefined;
        } else {
            if (options.keep_fargs && s instanceof AST_Lambda) s.each_argname(function(arg) {
                push_uniq(def.scope.enclosed, arg.definition());
            });
            if (options.keep_fnames) s.functions.each(function(d) {
                push_uniq(def.scope.enclosed, d);
            });
        }
        if (s === def.scope) break;
    }
});

AST_Symbol.DEFMETHOD("reference", function(options) {
    this.definition().references.push(this);
    this.mark_enclosed(options);
});

AST_BlockScope.DEFMETHOD("find_variable", function(name) {
    return this.variables.get(name)
        || this.parent_scope && this.parent_scope.find_variable(name);
});

AST_BlockScope.DEFMETHOD("def_function", function(symbol, init) {
    var def = this.def_variable(symbol, init);
    if (!def.init || def.init instanceof AST_LambdaDefinition) def.init = init;
    this.functions.set(symbol.name, def);
    return def;
});

AST_BlockScope.DEFMETHOD("def_variable", function(symbol, init) {
    var def = this.variables.get(symbol.name);
    if (def) {
        def.orig.push(symbol);
        if (def.init instanceof AST_LambdaExpression) def.init = init;
    } else {
        def = this.make_def(symbol, init);
        this.variables.set(symbol.name, def);
        def.global = !this.parent_scope;
    }
    return symbol.thedef = def;
});

function names_in_use(scope, options) {
    var names = scope.names_in_use;
    if (!names) {
        scope.cname = -1;
        scope.cname_holes = [];
        scope.names_in_use = names = new Dictionary();
        var cache = options.cache && options.cache.props;
        scope.enclosed.forEach(function(def) {
            if (def.unmangleable(options)) names.set(def.name, true);
            if (def.global && cache && cache.has(def.name)) {
                names.set(cache.get(def.name), true);
            }
        });
    }
    return names;
}

function next_mangled_name(def, options) {
    var scope = def.scope;
    var in_use = names_in_use(scope, options);
    var holes = scope.cname_holes;
    var names = new Dictionary();
    var scopes = [ scope ];
    def.forEach(function(sym) {
        var scope = sym.scope;
        do {
            if (member(scope, scopes)) break;
            names_in_use(scope, options).each(function(marker, name) {
                names.set(name, marker);
            });
            scopes.push(scope);
        } while (scope = scope.parent_scope);
    });
    var name;
    for (var i = 0; i < holes.length; i++) {
        name = base54(holes[i]);
        if (names.has(name)) continue;
        holes.splice(i, 1);
        in_use.set(name, true);
        return name;
    }
    while (true) {
        name = base54(++scope.cname);
        if (in_use.has(name) || RESERVED_WORDS[name] || options.reserved.has[name]) continue;
        if (!names.has(name)) break;
        holes.push(scope.cname);
    }
    in_use.set(name, true);
    return name;
}

AST_Symbol.DEFMETHOD("unmangleable", function(options) {
    var def = this.definition();
    return !def || def.unmangleable(options);
});

// labels are always mangleable
AST_Label.DEFMETHOD("unmangleable", return_false);

AST_Symbol.DEFMETHOD("definition", function() {
    return this.thedef;
});

function _default_mangler_options(options) {
    options = defaults(options, {
        eval        : false,
        ie          : false,
        keep_fargs  : false,
        keep_fnames : false,
        reserved    : [],
        toplevel    : false,
        v8          : false,
        webkit      : false,
    });
    if (!Array.isArray(options.reserved)) options.reserved = [];
    // Never mangle \`arguments\`
    push_uniq(options.reserved, "arguments");
    options.reserved.has = makePredicate(options.reserved);
    return options;
}

// We only need to mangle declaration nodes. Special logic wired into the code
// generator will display the mangled name if it is present (and for
// \`AST_SymbolRef\`s it will use the mangled name of the \`AST_SymbolDeclaration\`
// that it points to).
AST_Toplevel.DEFMETHOD("mangle_names", function(options) {
    options = _default_mangler_options(options);
    if (options.cache && options.cache.props) {
        var mangled_names = names_in_use(this, options);
        options.cache.props.each(function(mangled_name) {
            mangled_names.set(mangled_name, true);
        });
    }
    var cutoff = 36;
    var lname = -1;
    var redefined = [];
    var tw = new TreeWalker(function(node, descend) {
        var save_nesting;
        if (node instanceof AST_BlockScope) {
            // \`lname\` is incremented when we get to the \`AST_Label\`
            if (node instanceof AST_LabeledStatement) save_nesting = lname;
            if (options.webkit && node instanceof AST_IterationStatement && node.init instanceof AST_Let) {
                node.init.definitions.forEach(function(defn) {
                    defn.name.match_symbol(function(sym) {
                        if (!(sym instanceof AST_SymbolLet)) return;
                        var def = sym.definition();
                        var scope = sym.scope.parent_scope;
                        var redef = scope.def_variable(sym);
                        sym.thedef = def;
                        scope.to_mangle.push(redef);
                        def.redefined = function() {
                            return redef;
                        };
                    });
                }, true);
            }
            var to_mangle = node.to_mangle = [];
            node.variables.each(function(def, name) {
                if (def.unmangleable(options)) {
                    names_in_use(node, options).set(name, true);
                } else if (!defer_redef(def)) {
                    to_mangle.push(def);
                }
            });
            descend();
            if (options.cache && node instanceof AST_Toplevel) {
                node.globals.each(mangle);
            }
            if (node instanceof AST_Defun && tw.has_directive("use asm")) {
                var sym = new AST_SymbolRef(node.name);
                sym.scope = node;
                sym.reference(options);
            }
            if (to_mangle.length > cutoff) {
                var indices = to_mangle.map(function(def, index) {
                    return index;
                }).sort(function(i, j) {
                    return to_mangle[j].references.length - to_mangle[i].references.length || i - j;
                });
                to_mangle = indices.slice(0, cutoff).sort(function(i, j) {
                    return i - j;
                }).map(function(index) {
                    return to_mangle[index];
                }).concat(indices.slice(cutoff).sort(function(i, j) {
                    return i - j;
                }).map(function(index) {
                    return to_mangle[index];
                }));
            }
            to_mangle.forEach(mangle);
            if (node instanceof AST_LabeledStatement && !(options.v8 && in_label(tw))) lname = save_nesting;
            return true;
        }
        if (node instanceof AST_Label) {
            var name;
            do {
                name = base54(++lname);
            } while (RESERVED_WORDS[name]);
            node.mangled_name = name;
            return true;
        }
    });
    this.walk(tw);
    redefined.forEach(mangle);

    function mangle(def) {
        if (options.reserved.has[def.name]) return;
        def.mangle(options);
    }

    function defer_redef(def) {
        var sym = def.orig[0];
        var redef = def.redefined();
        if (!redef) {
            if (!(sym instanceof AST_SymbolConst)) return false;
            var scope = def.scope.resolve();
            if (def.scope === scope) return false;
            if (def.scope.parent_scope.find_variable(sym.name)) return false;
            redef = scope.def_variable(sym);
            scope.to_mangle.push(redef);
        }
        redefined.push(def);
        def.references.forEach(reference);
        if (sym instanceof AST_SymbolCatch || sym instanceof AST_SymbolConst) {
            reference(sym);
            def.redefined = function() {
                return redef;
            };
        }
        return true;

        function reference(sym) {
            sym.thedef = redef;
            sym.reference(options);
            sym.thedef = def;
        }
    }

    function in_label(tw) {
        var level = 0, parent;
        while (parent = tw.parent(level++)) {
            if (parent instanceof AST_Block) return parent instanceof AST_Toplevel && !options.toplevel;
            if (parent instanceof AST_LabeledStatement) return true;
        }
    }
});

AST_Toplevel.DEFMETHOD("find_colliding_names", function(options) {
    var cache = options.cache && options.cache.props;
    var avoid = Object.create(RESERVED_WORDS);
    options.reserved.forEach(to_avoid);
    this.globals.each(add_def);
    this.walk(new TreeWalker(function(node) {
        if (node instanceof AST_BlockScope) node.variables.each(add_def);
    }));
    return avoid;

    function to_avoid(name) {
        avoid[name] = true;
    }

    function add_def(def) {
        var name = def.name;
        if (def.global && cache && cache.has(name)) name = cache.get(name);
        else if (!def.unmangleable(options)) return;
        to_avoid(name);
    }
});

AST_Toplevel.DEFMETHOD("expand_names", function(options) {
    base54.reset();
    base54.sort();
    options = _default_mangler_options(options);
    var avoid = this.find_colliding_names(options);
    var cname = 0;
    this.globals.each(rename);
    this.walk(new TreeWalker(function(node) {
        if (node instanceof AST_BlockScope) node.variables.each(rename);
    }));

    function next_name() {
        var name;
        do {
            name = base54(cname++);
        } while (avoid[name]);
        return name;
    }

    function rename(def) {
        if (def.global && options.cache) return;
        if (def.unmangleable(options)) return;
        if (options.reserved.has[def.name]) return;
        var redef = def.redefined();
        var name = redef ? redef.rename || redef.name : next_name();
        def.rename = name;
        def.forEach(function(sym) {
            if (sym.definition() === def) sym.name = name;
        });
    }
});

AST_Node.DEFMETHOD("tail_node", return_this);
AST_Sequence.DEFMETHOD("tail_node", function() {
    return this.expressions[this.expressions.length - 1];
});

AST_Toplevel.DEFMETHOD("compute_char_frequency", function(options) {
    options = _default_mangler_options(options);
    base54.reset();
    var fn = AST_Symbol.prototype.add_source_map;
    try {
        AST_Symbol.prototype.add_source_map = function() {
            if (!this.unmangleable(options)) base54.consider(this.name, -1);
        };
        if (options.properties) {
            AST_Dot.prototype.add_source_map = function() {
                base54.consider(this.property, -1);
            };
            AST_Sub.prototype.add_source_map = function() {
                skip_string(this.property);
            };
        }
        base54.consider(this.print_to_string(), 1);
    } finally {
        AST_Symbol.prototype.add_source_map = fn;
        delete AST_Dot.prototype.add_source_map;
        delete AST_Sub.prototype.add_source_map;
    }
    base54.sort();

    function skip_string(node) {
        if (node instanceof AST_String) {
            base54.consider(node.value, -1);
        } else if (node instanceof AST_Conditional) {
            skip_string(node.consequent);
            skip_string(node.alternative);
        } else if (node instanceof AST_Sequence) {
            skip_string(node.tail_node());
        }
    }
});

var base54 = (function() {
    var freq = Object.create(null);
    function init(chars) {
        var array = [];
        for (var i = 0; i < chars.length; i++) {
            var ch = chars[i];
            array.push(ch);
            freq[ch] = -1e-2 * i;
        }
        return array;
    }
    var digits = init("0123456789");
    var leading = init("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ$_");
    var chars, frequency;
    function reset() {
        chars = null;
        frequency = Object.create(freq);
    }
    base54.consider = function(str, delta) {
        for (var i = str.length; --i >= 0;) {
            frequency[str[i]] += delta;
        }
    };
    function compare(a, b) {
        return frequency[b] - frequency[a];
    }
    base54.sort = function() {
        chars = leading.sort(compare).concat(digits).sort(compare);
    };
    base54.reset = reset;
    reset();
    function base54(num) {
        var ret = leading[num % 54];
        for (num = Math.floor(num / 54); --num >= 0; num >>= 6) {
            ret += chars[num & 0x3F];
        }
        return ret;
    }
    return base54;
})();
`},135(n){"use strict";n.exports=`/***********************************************************************

  A JavaScript tokenizer / parser / beautifier / compressor.
  https://github.com/mishoo/UglifyJS

  -------------------------------- (C) ---------------------------------

                           Author: Mihai Bazon
                         <mihai.bazon@gmail.com>
                       http://mihai.bazon.net/blog

  Distributed under the BSD license:

    Copyright 2012 (c) Mihai Bazon <mihai.bazon@gmail.com>

    Redistribution and use in source and binary forms, with or without
    modification, are permitted provided that the following conditions
    are met:

        * Redistributions of source code must retain the above
          copyright notice, this list of conditions and the following
          disclaimer.

        * Redistributions in binary form must reproduce the above
          copyright notice, this list of conditions and the following
          disclaimer in the documentation and/or other materials
          provided with the distribution.

    THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDER “AS IS” AND ANY
    EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
    IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
    PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER BE
    LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY,
    OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
    PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
    PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
    THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR
    TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF
    THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
    SUCH DAMAGE.

 ***********************************************************************/

"use strict";

function TreeTransformer(before, after) {
    TreeWalker.call(this);
    this.before = before;
    this.after = after;
}
TreeTransformer.prototype = new TreeWalker;

(function(DEF) {
    function do_list(list, tw) {
        return List(list, function(node) {
            return node.transform(tw, true);
        });
    }

    DEF(AST_Node, noop);
    DEF(AST_LabeledStatement, function(self, tw) {
        self.label = self.label.transform(tw);
        self.body = self.body.transform(tw);
    });
    DEF(AST_SimpleStatement, function(self, tw) {
        self.body = self.body.transform(tw);
    });
    DEF(AST_Block, function(self, tw) {
        self.body = do_list(self.body, tw);
    });
    DEF(AST_Do, function(self, tw) {
        self.body = self.body.transform(tw);
        self.condition = self.condition.transform(tw);
    });
    DEF(AST_While, function(self, tw) {
        self.condition = self.condition.transform(tw);
        self.body = self.body.transform(tw);
    });
    DEF(AST_For, function(self, tw) {
        if (self.init) self.init = self.init.transform(tw);
        if (self.condition) self.condition = self.condition.transform(tw);
        if (self.step) self.step = self.step.transform(tw);
        self.body = self.body.transform(tw);
    });
    DEF(AST_ForEnumeration, function(self, tw) {
        self.init = self.init.transform(tw);
        self.object = self.object.transform(tw);
        self.body = self.body.transform(tw);
    });
    DEF(AST_With, function(self, tw) {
        self.expression = self.expression.transform(tw);
        self.body = self.body.transform(tw);
    });
    DEF(AST_Exit, function(self, tw) {
        if (self.value) self.value = self.value.transform(tw);
    });
    DEF(AST_LoopControl, function(self, tw) {
        if (self.label) self.label = self.label.transform(tw);
    });
    DEF(AST_If, function(self, tw) {
        self.condition = self.condition.transform(tw);
        self.body = self.body.transform(tw);
        if (self.alternative) self.alternative = self.alternative.transform(tw);
    });
    DEF(AST_Switch, function(self, tw) {
        self.expression = self.expression.transform(tw);
        self.body = do_list(self.body, tw);
    });
    DEF(AST_Case, function(self, tw) {
        self.expression = self.expression.transform(tw);
        self.body = do_list(self.body, tw);
    });
    DEF(AST_Try, function(self, tw) {
        self.body = do_list(self.body, tw);
        if (self.bcatch) self.bcatch = self.bcatch.transform(tw);
        if (self.bfinally) self.bfinally = self.bfinally.transform(tw);
    });
    DEF(AST_Catch, function(self, tw) {
        if (self.argname) self.argname = self.argname.transform(tw);
        self.body = do_list(self.body, tw);
    });
    DEF(AST_Definitions, function(self, tw) {
        self.definitions = do_list(self.definitions, tw);
    });
    DEF(AST_VarDef, function(self, tw) {
        self.name = self.name.transform(tw);
        if (self.value) self.value = self.value.transform(tw);
    });
    DEF(AST_DefaultValue, function(self, tw) {
        self.name = self.name.transform(tw);
        self.value = self.value.transform(tw);
    });
    DEF(AST_Lambda, function(self, tw) {
        if (self.name) self.name = self.name.transform(tw);
        self.argnames = do_list(self.argnames, tw);
        if (self.rest) self.rest = self.rest.transform(tw);
        self.body = do_list(self.body, tw);
    });
    function transform_arrow(self, tw) {
        self.argnames = do_list(self.argnames, tw);
        if (self.rest) self.rest = self.rest.transform(tw);
        if (self.value) {
            self.value = self.value.transform(tw);
        } else {
            self.body = do_list(self.body, tw);
        }
    }
    DEF(AST_Arrow, transform_arrow);
    DEF(AST_AsyncArrow, transform_arrow);
    DEF(AST_Class, function(self, tw) {
        if (self.name) self.name = self.name.transform(tw);
        if (self.extends) self.extends = self.extends.transform(tw);
        self.properties = do_list(self.properties, tw);
    });
    DEF(AST_ClassProperty, function(self, tw) {
        if (self.key instanceof AST_Node) self.key = self.key.transform(tw);
        if (self.value) self.value = self.value.transform(tw);
    });
    DEF(AST_Call, function(self, tw) {
        self.expression = self.expression.transform(tw);
        self.args = do_list(self.args, tw);
    });
    DEF(AST_Sequence, function(self, tw) {
        self.expressions = do_list(self.expressions, tw);
    });
    DEF(AST_Await, function(self, tw) {
        self.expression = self.expression.transform(tw);
    });
    DEF(AST_Yield, function(self, tw) {
        if (self.expression) self.expression = self.expression.transform(tw);
    });
    DEF(AST_Dot, function(self, tw) {
        self.expression = self.expression.transform(tw);
    });
    DEF(AST_Sub, function(self, tw) {
        self.expression = self.expression.transform(tw);
        self.property = self.property.transform(tw);
    });
    DEF(AST_Spread, function(self, tw) {
        self.expression = self.expression.transform(tw);
    });
    DEF(AST_Unary, function(self, tw) {
        self.expression = self.expression.transform(tw);
    });
    DEF(AST_Binary, function(self, tw) {
        self.left = self.left.transform(tw);
        self.right = self.right.transform(tw);
    });
    DEF(AST_Conditional, function(self, tw) {
        self.condition = self.condition.transform(tw);
        self.consequent = self.consequent.transform(tw);
        self.alternative = self.alternative.transform(tw);
    });
    DEF(AST_Array, function(self, tw) {
        self.elements = do_list(self.elements, tw);
    });
    DEF(AST_DestructuredArray, function(self, tw) {
        self.elements = do_list(self.elements, tw);
        if (self.rest) self.rest = self.rest.transform(tw);
    });
    DEF(AST_DestructuredKeyVal, function(self, tw) {
        if (self.key instanceof AST_Node) self.key = self.key.transform(tw);
        self.value = self.value.transform(tw);
    });
    DEF(AST_DestructuredObject, function(self, tw) {
        self.properties = do_list(self.properties, tw);
        if (self.rest) self.rest = self.rest.transform(tw);
    });
    DEF(AST_Object, function(self, tw) {
        self.properties = do_list(self.properties, tw);
    });
    DEF(AST_ObjectProperty, function(self, tw) {
        if (self.key instanceof AST_Node) self.key = self.key.transform(tw);
        self.value = self.value.transform(tw);
    });
    DEF(AST_ExportDeclaration, function(self, tw) {
        self.body = self.body.transform(tw);
    });
    DEF(AST_ExportDefault, function(self, tw) {
        self.body = self.body.transform(tw);
    });
    DEF(AST_ExportReferences, function(self, tw) {
        self.properties = do_list(self.properties, tw);
    });
    DEF(AST_Import, function(self, tw) {
        if (self.all) self.all = self.all.transform(tw);
        if (self.default) self.default = self.default.transform(tw);
        if (self.properties) self.properties = do_list(self.properties, tw);
    });
    DEF(AST_Template, function(self, tw) {
        if (self.tag) self.tag = self.tag.transform(tw);
        self.expressions = do_list(self.expressions, tw);
    });
})(function(node, descend) {
    node.DEFMETHOD("transform", function(tw, in_list) {
        var x, y;
        tw.push(this);
        if (tw.before) x = tw.before(this, descend, in_list);
        if (typeof x === "undefined") {
            x = this;
            descend(x, tw);
            if (tw.after) {
                y = tw.after(x, in_list);
                if (typeof y !== "undefined") x = y;
            }
        }
        tw.pop();
        return x;
    });
});
`},426(n){"use strict";n.exports=`/***********************************************************************

  A JavaScript tokenizer / parser / beautifier / compressor.
  https://github.com/mishoo/UglifyJS

  -------------------------------- (C) ---------------------------------

                           Author: Mihai Bazon
                         <mihai.bazon@gmail.com>
                       http://mihai.bazon.net/blog

  Distributed under the BSD license:

    Copyright 2012 (c) Mihai Bazon <mihai.bazon@gmail.com>

    Redistribution and use in source and binary forms, with or without
    modification, are permitted provided that the following conditions
    are met:

        * Redistributions of source code must retain the above
          copyright notice, this list of conditions and the following
          disclaimer.

        * Redistributions in binary form must reproduce the above
          copyright notice, this list of conditions and the following
          disclaimer in the documentation and/or other materials
          provided with the distribution.

    THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDER “AS IS” AND ANY
    EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
    IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
    PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER BE
    LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY,
    OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
    PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
    PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
    THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR
    TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF
    THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
    SUCH DAMAGE.

 ***********************************************************************/

"use strict";

function characters(str) {
    return str.split("");
}

function member(name, array) {
    return array.indexOf(name) >= 0;
}

function find_if(func, array) {
    for (var i = array.length; --i >= 0;) if (func(array[i])) return array[i];
}

function configure_error_stack(ex, cause) {
    var stack = ex.name + ": " + ex.message;
    Object.defineProperty(ex, "stack", {
        get: function() {
            if (cause) {
                cause.name = "" + ex.name;
                stack = "" + cause.stack;
                var msg = "" + cause.message;
                cause = null;
                var index = stack.indexOf(msg);
                if (index < 0) {
                    index = 0;
                } else {
                    index += msg.length;
                    index = stack.indexOf("\\n", index) + 1;
                }
                stack = stack.slice(0, index) + stack.slice(stack.indexOf("\\n", index) + 1);
            }
            return stack;
        },
    });
}

function DefaultsError(msg, defs) {
    this.message = msg;
    this.defs = defs;
    try {
        throw new Error(msg);
    } catch (cause) {
        configure_error_stack(this, cause);
    }
}
DefaultsError.prototype = Object.create(Error.prototype);
DefaultsError.prototype.constructor = DefaultsError;
DefaultsError.prototype.name = "DefaultsError";

function defaults(args, defs, croak) {
    if (croak) for (var i in args) {
        if (HOP(args, i) && !HOP(defs, i)) throw new DefaultsError("\`" + i + "\` is not a supported option", defs);
    }
    for (var i in args) {
        if (HOP(args, i)) defs[i] = args[i];
    }
    return defs;
}

function noop() {}
function return_false() { return false; }
function return_true() { return true; }
function return_this() { return this; }
function return_null() { return null; }

var List = (function() {
    function List(a, f) {
        var ret = [];
        for (var i = 0; i < a.length; i++) {
            var val = f(a[i], i);
            if (val === skip) continue;
            if (val instanceof Splice) {
                ret.push.apply(ret, val.v);
            } else {
                ret.push(val);
            }
        }
        return ret;
    }
    List.is_op = function(val) {
        return val === skip || val instanceof Splice;
    };
    List.splice = function(val) {
        return new Splice(val);
    };
    var skip = List.skip = {};
    function Splice(val) {
        this.v = val;
    }
    return List;
})();

function push_uniq(array, el) {
    if (array.indexOf(el) < 0) return array.push(el);
}

function string_template(text, props) {
    return text.replace(/\\{([^{}]+)\\}/g, function(str, p) {
        var value = p == "this" ? props : props[p];
        if (value instanceof AST_Node) return value.print_to_string();
        if (value instanceof AST_Token) return value.file + ":" + value.line + "," + value.col;
        return value;
    });
}

function remove(array, el) {
    var index = array.indexOf(el);
    if (index >= 0) array.splice(index, 1);
}

function makePredicate(words) {
    if (!Array.isArray(words)) words = words.split(" ");
    var map = Object.create(null);
    words.forEach(function(word) {
        map[word] = true;
    });
    return map;
}

function all(array, predicate) {
    for (var i = array.length; --i >= 0;)
        if (!predicate(array[i], i))
            return false;
    return true;
}

function Dictionary() {
    this.values = Object.create(null);
}
Dictionary.prototype = {
    set: function(key, val) {
        if (key == "__proto__") {
            this.proto_value = val;
        } else {
            this.values[key] = val;
        }
        return this;
    },
    add: function(key, val) {
        var list = this.get(key);
        if (list) {
            list.push(val);
        } else {
            this.set(key, [ val ]);
        }
        return this;
    },
    get: function(key) {
        return key == "__proto__" ? this.proto_value : this.values[key];
    },
    del: function(key) {
        if (key == "__proto__") {
            delete this.proto_value;
        } else {
            delete this.values[key];
        }
        return this;
    },
    has: function(key) {
        return key == "__proto__" ? "proto_value" in this : key in this.values;
    },
    all: function(predicate) {
        for (var i in this.values)
            if (!predicate(this.values[i], i)) return false;
        if ("proto_value" in this && !predicate(this.proto_value, "__proto__")) return false;
        return true;
    },
    each: function(f) {
        for (var i in this.values)
            f(this.values[i], i);
        if ("proto_value" in this) f(this.proto_value, "__proto__");
    },
    size: function() {
        return Object.keys(this.values).length + ("proto_value" in this);
    },
    map: function(f) {
        var ret = [];
        for (var i in this.values)
            ret.push(f(this.values[i], i));
        if ("proto_value" in this) ret.push(f(this.proto_value, "__proto__"));
        return ret;
    },
    clone: function() {
        var ret = new Dictionary();
        this.each(function(value, i) {
            ret.set(i, value);
        });
        return ret;
    },
    toObject: function() {
        var obj = {};
        this.each(function(value, i) {
            obj["$" + i] = value;
        });
        return obj;
    },
};
Dictionary.fromObject = function(obj) {
    var dict = new Dictionary();
    for (var i in obj)
        if (HOP(obj, i)) dict.set(i.slice(1), obj[i]);
    return dict;
};

function HOP(obj, prop) {
    return Object.prototype.hasOwnProperty.call(obj, prop);
}

// return true if the node at the top of the stack (that means the
// innermost node in the current output) is lexically the first in
// a statement.
function first_in_statement(stack, arrow, export_default) {
    var node = stack.parent(-1);
    for (var i = 0, p; p = stack.parent(i++); node = p) {
        if (is_arrow(p)) {
            return arrow && p.value === node;
        } else if (p instanceof AST_Binary) {
            if (p.left === node) continue;
        } else if (p.TYPE == "Call") {
            if (p.expression === node) continue;
        } else if (p instanceof AST_Conditional) {
            if (p.condition === node) continue;
        } else if (p instanceof AST_ExportDefault) {
            return export_default;
        } else if (p instanceof AST_PropAccess) {
            if (p.expression === node) continue;
        } else if (p instanceof AST_Sequence) {
            if (p.expressions[0] === node) continue;
        } else if (p instanceof AST_SimpleStatement) {
            return true;
        } else if (p instanceof AST_Template) {
            if (p.tag === node) continue;
        } else if (p instanceof AST_UnaryPostfix) {
            if (p.expression === node) continue;
        }
        return false;
    }
}

function DEF_BITPROPS(ctor, props) {
    if (props.length > 31) throw new Error("Too many properties: " + props.length + "\\n" + props.join(", "));
    props.forEach(function(name, pos) {
        var mask = 1 << pos;
        Object.defineProperty(ctor.prototype, name, {
            get: function() {
                return !!(this._bits & mask);
            },
            set: function(val) {
                if (val)
                    this._bits |= mask;
                else
                    this._bits &= ~mask;
            },
        });
    });
}
`},482(n){"use strict";n.exports=JQ},820(){},484(){}},e={};function t(r){var o=e[r];if(o!==void 0)return o.exports;var i=e[r]={exports:{}};return n[r](i,i.exports,t),i.exports}t(219)})();