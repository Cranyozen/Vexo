// Standalone OCCT test, compiled with the reader's inflate implementation.
// Include the translation unit to exercise internal XT records without a CAD fixture.
#include "../src/io_sldprt/sw_revolve.cpp"
#include <BRepAdaptor_Curve.hxx>
#include <iostream>
using namespace Vexo::IO::Sw;

int main() try {
    Graph g;
    auto& n=g.nodes;
    const double h=std::sqrt(0.5);
    n[1].type=124;
    n[1].f[7]=2;
    n[2].type=126;
    n[2].f={0,0,2,1,3,2,0,0,2,2,1,0,0,0,4,3,4,5,6,6};
    n[3].type=45;
    n[3].values={.001,0,0,1, .001,0,.001,1,
                 .001*h,.001*h,0,h, .001*h,.001*h,.001*h,h,
                 0,.001,0,1, 0,.001,.001,1};
    n[4].type=n[5].type=127;
    n[4].values={3,3};
    n[5].values={2,2};
    n[6].type=128;
    n[6].values={0,1};
    const auto quarter=nurbsSurface(g,n[1]);
    require(quarter->Value(.5,.5).Distance(gp_Pnt(h,h,.5))<1e-10);
    std::cout<<"Rational surface passed"<<std::endl;

    // Second patch is a bilinear saddle z=0.5+0.1*x*y.
    n[2].f={0,0,1,1,2,2,0,0,2,2,0,0,0,0,3,3,5,5,6,6};
    n[3].values.clear();
    for (double x : {-.5,1.5}) {
        for (double y : {-.5,1.5}) {
            n[3].values.insert(n[3].values.end(),{x*.001,y*.001,(.5+.1*x*y)*.001});
        }
    }
    const auto saddle=nurbsSurface(g,n[1]);
    BRepAdaptor_Curve line(surfaceIntersection(quarter,saddle,gp_Pnt(h,h,.55),
        gp_Pnt(.6,.8,.548)));
    double error=0;
    for (int i=0;i<=100;++i) {
        const auto p=line.Value(line.FirstParameter()+(line.LastParameter()-line.FirstParameter())*i/100.);
        error=std::max(error,std::abs(std::hypot(p.X(),p.Y())-1));
        error=std::max(error,std::abs(p.Z()-.5-.1*p.X()*p.Y()));
    }
    std::cout<<"Intersection residual (mm) "<<error<<std::endl;
    require(error<1e-6);

    Node fin;
    fin.f[7]=7;
    n[7].type=133;
    n[7].f[7]=8;
    n[7].f[15]=1;
    n[8].type=137;
    n[8].f[7]=1;
    n[8].f[8]=9;
    n[9].type=134;
    n[9].f[7]=10;
    n[10].type=136;
    n[10].f={2,3,3,2,0,0,0,1,1,3,4,6};
    n[3].values={.001,0,1,.001*h,.001*h,h,0,.001,1};
    Handle(Geom_Plane) plane=new Geom_Plane(gp::XOY());
    BRepAdaptor_Curve arc(uvEdge(g,fin,1,plane,gp_Pnt(1,0,0),gp_Pnt(0,1,0)));
    require(arc.Value(.5).Distance(gp_Pnt(h,h,0))<1e-6);
    std::cout<<"Rational UV arc passed"<<std::endl;

    n[10].f[2]=4;
    n[3].values={.001,0,0,1,.001*h,.001*h,0,h,0,.001,0,1};
    BRepAdaptor_Curve spatial(trimmedSpline(g,n[7],n[9],gp_Pnt(1,0,0),gp_Pnt(0,1,0)));
    require(spatial.Value(.5).Distance(gp_Pnt(h,h,0))<1e-9);
    n[3].values[7]=0;
    bool rejected=false;
    try {
        trimmedSpline(g,n[7],n[9],gp_Pnt(1,0,0),gp_Pnt(0,1,0));
    }
    catch (const std::runtime_error&) {
        rejected=true;
    }
    require(rejected);
    std::cout<<"Rational 3D trim and zero-weight rejection passed"<<std::endl;

    n[10].f={2,4,2,5,0,1,1,0,1,3,4,6};
    n[3].values={0,0,.001,0,.001,.001,0,.001};
    n[4].values={1,1,1,1,1};
    n[6].values={0,1,2,3,4};
    n[7].f[14]=3.5;
    n[7].f[15]=.5;
    BRepAdaptor_Curve wrapped(uvEdge(g,fin,1,plane,gp_Pnt(.125,.125,0),gp_Pnt(.875,.125,0)));
    require(wrapped.Value((wrapped.FirstParameter()+wrapped.LastParameter())/2).Distance(gp_Pnt(.5,0,0))<1e-6);
    std::cout<<"Periodic UV trim passed"<<std::endl;
    // A four-edge window across the U seam of a periodic quadratic tube.
    n[2].f={1,0,2,1,4,2,0,0,5,2,0,1,0,0,3,11,4,5,6,12};
    n[11].type=45;
    n[11].values={0,0,0, 0,0,.001, .001,0,0, .001,0,.001,
                  .001,.001,0, .001,.001,.001, 0,.001,0, 0,.001,.001};
    n[12].type=128;
    n[12].values={0,1};
    const auto tube=nurbsSurface(g,n[1]);
    require(tube->IsUPeriodic());
    n[10].f={1,2,2,2,0,0,0,0,1,3,5,12};
    n[7].f[14]=0;
    n[7].f[15]=1;
    const double edges[][4]={{3.5,.2,4.5,.2},{.5,.2,.5,.8},{.5,.8,-.5,.8},{3.5,.8,3.5,.2}};
    gp_Pnt2d tail;
    BRepBuilderAPI_MakeWire wire;
    for (int i=0; i<4; ++i) {
        const auto& p=edges[i];
        n[3].values.assign(p,p+4);
        wire.Add(uvEdge(g,fin,1,tube,tube->Value(p[0],p[1]),tube->Value(p[2],p[3]),
                        i ? &tail : nullptr,&tail));
        require(wire.IsDone());
    }
    require(tail.Distance(gp_Pnt2d(3.5,.2))<1e-9);
    const auto window=BRepBuilderAPI_MakeFace(tube,wire.Wire(),true).Face();
    require(BRepCheck_Analyzer(window).IsValid());
    GProp_GProps props;
    BRepGProp::SurfaceProperties(window,props,1e-8);
    require(props.Mass()>.4 && props.Mass()<.6);
    std::cout<<"Periodic window area (mm^2) "<<props.Mass()<<std::endl;
    return 0;
}
catch (const Standard_Failure& e) {
    std::cerr<<e.GetMessageString()<<std::endl;
    return 1;
}
catch (const std::exception& e) {
    std::cerr<<e.what()<<std::endl;
    return 2;
}
