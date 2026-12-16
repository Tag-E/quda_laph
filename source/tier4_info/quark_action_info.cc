#include "tier4_info/quark_action_info.h"
#include "tier4_info/quda_info.h"
#include "tier1_infrastructure/laph_stdio.h"   // errorLaph: the exponentiated clover term without QUDA's support

using namespace std;

namespace LaphEnv {

// For all fermion actions, we must have
//
//    ivalues[0]= 0,1, or 2   flavor
//                   0 = light u,d  1 = strange, 2 = charm
//    ivalues[1]= 0 or 1   temporal boundary conditions
//                   0 =antiperiodic   1 = periodic
//
//    rvalues[0] =  factor to multiply solution by (if want
//                   normalization different from quda)
//
// The entries after these (ivalues[2], ... and rvalues[1], ...) are
// action-specific and are documented with each action below; e.g. for
// WILSON_CLOVER, ivalues[2] is the exponentiated-clover flag (0 = usual
// linear SW term, 1 = exponentiated SW term).

// ************************************************************

QuarkActionInfo::QuarkActionInfo(const XMLHandler& xml_in)
{
 XMLHandler xmlr(xml_in, "QuarkActionInfo");
 string name;
 xmlread(xmlr,"Name",name,"QuarkActionInfo");
 if (name=="WILSON_CLOVER"){
    set_info_wilson_clover(xmlr);}
 else{
    xmlreadfail(xmlr,"QuarkActionInfo","Unsupported name in QuarkActionInfo");}
}


     // copy constructor

QuarkActionInfo::QuarkActionInfo(const QuarkActionInfo& rhs)
                : svalues(rhs.svalues), ivalues(rhs.ivalues), 
                  rvalues(rhs.rvalues) {}

	
QuarkActionInfo& QuarkActionInfo::operator=(const QuarkActionInfo& rhs)
{
 svalues = rhs.svalues;
 ivalues = rhs.ivalues;
 rvalues = rhs.rvalues;
 return *this;
}


//throws an error if the two classes do not match
void QuarkActionInfo::checkEqual(const QuarkActionInfo& rhs) const
{
 if (!((*this)==rhs)){
    throw(std::invalid_argument("QuarkActionInfo contents do not match"));}
}


bool QuarkActionInfo::operator==(const QuarkActionInfo& rhs) const
{
 for (uint k=0;k<svalues.size();++k){
    if (svalues[k]!=rhs.svalues[k]){
       return false;}}
 for (uint k=0;k<ivalues.size();++k){
    if (ivalues[k]!=rhs.ivalues[k]){
       return false;}}
 for (uint k=0;k<rvalues.size();++k){
    if (std::abs(rvalues[k]-rhs.rvalues[k])>1e-12){
       return false;}}
 return true;
}


//returns a string with the details of the quark action
string QuarkActionInfo::output(int indent) const
{
 XMLHandler xmlh;
 output(xmlh);
 return xmlh.output(indent);
}


//function to output the detail of the quark action to xml
void QuarkActionInfo::output(XMLHandler& xmlout) const
{
 if (svalues[0]=="WILSON_CLOVER"){
    output_wilson_clover(xmlout);}
}


//set the QUDA inverter params
void QuarkActionInfo::setQudaInvertParam(QudaInvertParam& invParam) const
{
 if (svalues[0]=="WILSON_CLOVER"){
    setQudaInvertParam_wilson_clover(invParam);}
}


// ****************************************************************

//    rvalues[0] =  factor to multiply solution by (if want
//                   normalization different from quda)
//    rvalues[1]= mass
//    rvalues[2]= kappa
//    rvalues[3]= anisotropy
//    rvalues[4]= clover coefficient space-space
//    rvalues[5]= clover coefficient space-time
//    rvalues[6]= tadpole coefficient

//    ivalues[0]= 0, 1, or 2   flavor
//                   0 = light u,d  1 = strange, 2 = charm
//    ivalues[1]= 0 or 1   temporal boundary conditions
//                   0 =antiperiodic   1 = periodic
//    ivalues[2]= 0 or 1   exponentiated clover term
//                   0 = linear (default)   1 = exponential

//initialize the class attributes from the xml input, in the WILSON_CLOVER case
void QuarkActionInfo::set_info_wilson_clover(XMLHandler& xmlr)
{
 svalues.resize(1);
 ivalues.resize(3);
 rvalues.resize(7);
 svalues[0]="WILSON_CLOVER";
 bool calcmass=true;
 bool calckappa=true;
 if (xml_tag_count(xmlr,"Mass")==1){
    xmlread(xmlr,"Mass",rvalues[1],"QuarkActionInfo");
    calcmass=false;}
 if (xml_tag_count(xmlr,"Kappa")==1){
    xmlread(xmlr,"Kappa",rvalues[2],"QuarkActionInfo");
    calckappa=false;}
 if ((calcmass)&&(calckappa)){
    xmlreadfail(xmlr,"QuarkActionInfo","At least one of <Mass> or <Kappa> must be presented");}
 if (calcmass){
    rvalues[1]=0.5/rvalues[2]-4.0;}
 if (calckappa){
    rvalues[2]=0.5/(rvalues[1]+4.0);}
// rvalues[0]=2.0*rvalues[2];
 rvalues[0]=1.0;
 rvalues[3]=1.0;
 xmlreadif(xmlr,"Anisotropy",rvalues[3],"QuarkActionInfo");
 if (std::abs(rvalues[3]-1.0)<1e-12){
    xmlread(xmlr,"clovCoeff",rvalues[4],"QuarkActionInfo");
    rvalues[5]=rvalues[4];}
 else{
    xmlread(xmlr,"clovCoeffSS",rvalues[4],"QuarkActionInfo");
    xmlread(xmlr,"clovCoeffST",rvalues[5],"QuarkActionInfo");}
 rvalues[6]=1.0;
 xmlreadif(xmlr,"Tadpole",rvalues[6],"QuarkActionInfo");
 string flavor;
 xmlread(xmlr,"Flavor",flavor,"QuarkActionInfo");
 if ((flavor=="light")||(flavor=="ud")||(flavor=="u")||(flavor=="d")||(flavor=="l")){
    ivalues[0]=0;}
 else if ((flavor=="s")||(flavor=="strange")){
    ivalues[0]=1;}
 else if ((flavor=="c")||(flavor=="charm")){
    ivalues[0]=2;}
 else{
    xmlreadfail(xmlr,"QuarkActionInfo","Invalid flavor");}
 ivalues[1]=0;
 string timebc;
 if (xmlreadif(xmlr,"TimeBC",timebc,"QuarkActionInfo")){
    if (timebc=="periodic"){
       ivalues[1]=1;}
    else if (timebc=="antiperiodic"){
       ivalues[1]=0;}
    else{
       xmlreadfail(xmlr,"QuarkActionInfo","Invalid temporal boundary condition");}}

    // Optional <ExponentialClover> tag: selects the exponentiated clover (SW) term.
    // The tag's value is read, not just its presence, so that "false" really
    // switches the exponentiated term off.  Accepted forms:
    //   no tag                                      -> linear SW term (default)
    //   <ExponentialClover/>             (empty tag) -> exponentiated SW term
    //   <ExponentialClover>true</ExponentialClover>  -> exponentiated SW term
    //   <ExponentialClover>false</ExponentialClover> -> linear SW term
    // Anything else is an input error.  The "true" form is also what
    // output_wilson_clover() writes into the file headers, and those headers
    // are read back through this constructor (and compared with checkEqual),
    // so the empty tag, "true" and a missing tag must keep their meaning.
 ivalues[2]=0;
 int nexpclov=xml_tag_count(xmlr,"ExponentialClover");  // occurrences in <QuarkActionInfo> and its direct children
 if (nexpclov>1){
    xmlreadfail(xmlr,"QuarkActionInfo","At most one <ExponentialClover> tag is allowed");}
 if (nexpclov==1){
       // XMLHandler(handler, tag) builds a handler rooted at that tag.  The tag
       // name is passed as a std::string on purpose: that overload searches only
       // the root and its direct children (as xml_tag_count above does), while
       // the const char* overload would search the whole subtree.
    XMLHandler xmlec(xmlr,string("ExponentialClover"));
       // The empty tag <ExponentialClover/> has no text child.  It must be
       // detected before calling xmlread, because xmlread runs with exceptions on
       // and XMLHandler::get_text_content() throws for an element without text.
    string expclov;   // stays "" for the empty tag
    if (!xmlec.is_empty_tag()){
       xmlread(xmlr,"ExponentialClover",expclov,"QuarkActionInfo");}
       // A value of blanks only is no value at all for the XML parser, so
       // <ExponentialClover> </ExponentialClover> is an empty tag as well.
       // tidyString strips tabs, newlines and leading/trailing blanks.
    expclov=tidyString(expclov);
    if ((expclov.empty())||(expclov=="true")){
       ivalues[2]=1;}
    else if (expclov=="false"){
       ivalues[2]=0;}
    else{
       xmlreadfail(xmlr,"QuarkActionInfo",
                   "Invalid <ExponentialClover> value: must be empty, true or false");}}
}


//output the class attributes to xml file, in the WILSON_CLOVER case
void QuarkActionInfo::output_wilson_clover(XMLHandler& xmlout) const
{
 xmlout.set_root("QuarkActionInfo");
 string flavor=(ivalues[0]==0)?"ud":((ivalues[0]==1)?"s":"c");
 xmlout.put_child("Name","WILSON_CLOVER");
 xmlout.put_child("Flavor",flavor);
 xmlout.put_child("Mass",make_string(rvalues[1]));
 xmlout.put_child("Kappa",make_string(rvalues[2]));
 xmlout.put_child("Anisotropy",make_string(rvalues[3]));
 if (std::abs(rvalues[3]-1.0)<1e-12){
    xmlout.put_child("clovCoeff",make_string(rvalues[4]));}
 else{
    xmlout.put_child("clovCoeffSS",make_string(rvalues[4]));
    xmlout.put_child("clovCoeffST",make_string(rvalues[5]));}
 xmlout.put_child("Tadpole",make_string(rvalues[6]));
 string timebc=(ivalues[1]==0)?"antiperiodic":"periodic";
 xmlout.put_child("TimeBC",timebc);
 if (ivalues[2]==1){
    xmlout.put_child("ExponentialClover","true");}
}


    // Use Dirac-Pauli spin basis

//set the QUDA inverter params in the WILSON_CLOVER case
void QuarkActionInfo::setQudaInvertParam_wilson_clover(QudaInvertParam& invParam) const
{
 invParam.gamma_basis = QUDA_DIRAC_PAULI_GAMMA_BASIS;
// invParam.gamma_basis = QUDA_DEGRAND_ROSSI_GAMMA_BASIS;
 invParam.dirac_order = QUDA_DIRAC_ORDER;
 invParam.dslash_type = QUDA_CLOVER_WILSON_DSLASH;
 //invParam.dslash_type = QUDA_WILSON_DSLASH;
 //invParam.mass_normalization = QUDA_KAPPA_NORMALIZATION;
 invParam.mass_normalization = QUDA_MASS_NORMALIZATION;
 invParam.kappa = rvalues[2];
 invParam.mass = rvalues[1];
 invParam.clover_cpu_prec = QudaInfo::get_cpu_prec();
 invParam.clover_cuda_prec = QudaInfo::get_cuda_prec();
 invParam.clover_cuda_prec_sloppy = QudaInfo::get_cuda_prec_sloppy();
 invParam.clover_cuda_prec_refinement_sloppy = QudaInfo::get_cuda_prec_sloppy();
 invParam.clover_cuda_prec_precondition = QudaInfo::get_cuda_prec_sloppy();
 invParam.clover_cuda_prec_eigensolver = QudaInfo::get_cuda_prec_sloppy();
 invParam.clover_order = QUDA_PACKED_CLOVER_ORDER;
// invParam.clover_order = QUDA_FLOAT8_CLOVER_ORDER;
 invParam.clover_coeff = rvalues[4]*rvalues[2];
 invParam.clover_rho = 0.0;
     // The exponentiated clover term (ivalues[2]==1, from <ExponentialClover>) is selected by QUDA's field
     // clover_exponential, which only a QUDA that implements the term has: upstream QUDA does not.  CMake
     // defines HAVE_CLOVER_EXPONENTIAL when the quda.h of the QUDA it builds against declares the field
     // (source/CMakeLists.txt).  Without it QUDA can only apply the linear term, so a request for the
     // exponentiated one stops the run here (errorLaph, on every rank): this function is the only place where
     // the flag reaches QUDA (the multigrid set-up calls it too), and it runs when a perambulator task sets up
     // its solver (setInverter), before any solve.  The check is deliberately not made where <ExponentialClover>
     // is read: the same reader also reads the headers of existing perambulator files, which the check and
     // merge tasks must still be able to read in such a build (wiki/Building.md#which-quda).
#ifdef HAVE_CLOVER_EXPONENTIAL
 invParam.clover_exponential = ivalues[2];
#else
 if (ivalues[2]==1){
    errorLaph("<ExponentialClover> needs a QUDA with the exponentiated clover term (the field clover_exponential "
              "of QudaInvertParam), but this build of quda_laph uses a QUDA without it: see "
              "wiki/Building.md#which-quda");}
#endif
// invParam.clover_csw = clover_csw;
// invParam.compute_clover_trlog = compute_clover_trlog ? 1 : 0;
 invParam.Ls = 1;    
 invParam.compute_clover = 1;
 invParam.compute_clover_inverse = 1;
 invParam.compute_clover_trlog = 1;
 invParam.clover_location = QUDA_CUDA_FIELD_LOCATION;
 invParam.struct_size = sizeof(invParam);
}

  // ************************************************************
}
