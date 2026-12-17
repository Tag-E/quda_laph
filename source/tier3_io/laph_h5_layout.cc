#include "tier3_io/laph_h5_layout.h"
#include "tier1_infrastructure/laph_stdio.h"    // errorLaph, make_strf, make_str
#include "tier1_infrastructure/utils.h"         // isPrimaryRank, broadcastString
#include "tier2_containers/layout_info.h"       // the lattice extents

#include <cstdlib>    // std::getenv
#include <ctime>      // std::time, std::localtime, std::strftime

using namespace std;

namespace LaphEnv {


// *************************************************************************************************************
// *                                                                                                           *
// *   Names and texts.  They are those of distillation_workspace's converter (quda-laph-run/scripts/          *
// *   h5_convert.py: DATASET_NAME, AXES, LAYOUT_VERSION, and the attribute texts of create_output), so that   *
// *   the files are read alike; a change here is a change of the files' layout (wiki/Output-files.md).        *
// *                                                                                                           *
// *************************************************************************************************************

std::string LaphH5Layout::datasetName(LaphH5Kind kind)
{
 switch (kind){
    case LaphH5Kind::SmearedGaugeField: return "gauge";
    case LaphH5Kind::Eigenvectors:      return "eigvecs";
    case LaphH5Kind::Eigenvalues:       return "eigenvalues";
    case LaphH5Kind::Perambulators:     return "peram";
    case LaphH5Kind::GenPerambulators:  return "genperamb";}
 return "";
}


std::string LaphH5Layout::axes(LaphH5Kind kind)
{
 switch (kind){
    case LaphH5Kind::SmearedGaugeField: return "mu, t, z, y, x, row, col";
    case LaphH5Kind::Eigenvectors:      return "t, n, z, y, x, color";
    case LaphH5Kind::Eigenvalues:       return "t, n";
    case LaphH5Kind::Perambulators:     return "t_snk, n_snk, k_src, s_snk, s_src";
    case LaphH5Kind::GenPerambulators:  return "g, i_q, i_t, n_snk, k_src, s_snk, s_src";}
 return "";
}


int LaphH5Layout::layoutVersion(LaphH5Kind kind)
{
 switch (kind){
    case LaphH5Kind::SmearedGaugeField: return 1;
    case LaphH5Kind::Eigenvectors:      return 2;
    case LaphH5Kind::Eigenvalues:       return 2;
    case LaphH5Kind::Perambulators:     return 2;
    case LaphH5Kind::GenPerambulators:  return 3;}
 return 0;
}


std::string LaphH5Layout::storedQuantity(LaphH5Kind kind)
{
 switch (kind){
    case LaphH5Kind::SmearedGaugeField:
       return "U_mu(x): the stout-smeared gauge links, gauge[mu, t, z, y, x, row, col] for the direction "
              "mu = 0, 1, 2, 3 = x, y, z, t; only the spatial links are smeared, the time links are those of the "
              "configuration, without the antiperiodic sign of the quarks";
    case LaphH5Kind::Eigenvectors:
       return "v_n(x, t): the color vector of LapH eigenvector n on time slice t, eigvecs[t, n, z, y, x, color]";
    case LaphH5Kind::Eigenvalues:
       return "lambda_n(t): the n-th eigenvalue of -Laplacian (the 3D gauge-covariant Laplacian of the "
              "stout-smeared links) on time slice t, in lattice units; eigenvalues[t, n] belongs to the "
              "eigenvector eigvecs[t, n] of the eigenvector file";
    case LaphH5Kind::Perambulators:
       return "tau(t_snk, t_src) = V^dag(t_snk) M^-1(t_snk, t_src) V(t_src), without quda_laph's trailing gamma_4";
    case LaphH5Kind::GenPerambulators:
       return "J_G(t_snk, t, t_src; q) = sum_x exp(-i q.x) V^dag(t_snk) M^-1(t_snk; x, t) G "
              "M^-1(x, t; t_src) V(t_src), summed over the sites x of the time slice t = ins_times[i_t], "
              "with q = 2 pi (nx/X, ny/Y, nz/Z) for (nx, ny, nz) = momenta[i_q], without quda_laph's "
              "trailing gamma_4";}
 return "";
}


std::string LaphH5Layout::formatText()
{
 return "quda_laph HDF5 output (https://github.com/Tag-E/quda_laph/wiki/Output-files)";
}


std::string LaphH5Layout::missingValueText()
{
 return "NaN + NaN j for every record that is not on file (see n_missing_records)";
}


std::string LaphH5Layout::spinIndexingText()
{
 return "0-based: s = 0, 1, 2, 3";
}


std::string LaphH5Layout::eigvecPhaseConventionText()
{
 return "colour 0 of site (0, 0, 0) is real and positive on every time slice (quda_laph)";
}


std::string LaphH5Layout::momentumPhaseConventionText()
{
 return "exp(-i q.x) = exp(-2 pi i (nx x/X + ny y/Y + nz z/Z)) at the insertion site, x, y, z = "
        "global site coordinates (origin at site 0); with sink interpolators O(p) = sum_x exp(-i p.x) "
        "O(x), momentum conservation reads p_snk = p_src - q (quda_laph commit 5bec64d)";
}


std::string LaphH5Layout::eigenvalueOrderingText()
{
 return "ascending in n on every time slice (as sorted by QUDA's eigensolver)";
}


std::string LaphH5Layout::writtenAt()
{
 string result;
 if (isPrimaryRank()){
    std::time_t now=std::time(nullptr);
    char buf[32];
    std::strftime(buf,sizeof(buf),"%Y-%m-%dT%H:%M:%S",std::localtime(&now));
    result=buf;}
#ifdef ARCH_PARALLEL
 broadcastString(result);
#endif
 return result;
}


// *************************************************************************************************************
// *                                                                                                           *
// *   Attributes common to all files                                                                          *
// *                                                                                                           *
// *************************************************************************************************************

void LaphH5Layout::writeCommonAttributes(HDF5Handler& h5, LaphH5Kind kind, const std::string& ensemble, int cfg,
                                         int nev, const std::string& header_xml)
{
 const vector<int>& ext=LayoutInfo::getLattExtents();
 vector<int64_t> extents(ext.begin(),ext.end());       // [Lx, Ly, Lz, Lt], as the converter's lattice_extents
    // the job, from the environment of a SLURM job (empty outside one): the same value on every rank
 auto env=[](const char* name){const char* v=std::getenv(name); return string((v)?v:"");};
 h5.setStringAttribute("/","format",formatText());
 h5.setIntAttribute("/","layout_version",layoutVersion(kind));
 h5.setStringAttribute("/","ensemble",ensemble);
 h5.setIntAttribute("/","cfg",cfg);
 h5.setIntArrayAttribute("/","lattice_extents",extents);
 h5.setIntAttribute("/","nt",extents[3]);
 if (kind!=LaphH5Kind::SmearedGaugeField) h5.setIntAttribute("/","nev",nev);
 h5.setStringAttribute("/","axes",axes(kind));
 h5.setStringAttribute("/","header_xml",header_xml);
 h5.setStringAttribute("/","job_name",env("SLURM_JOB_NAME"));
 h5.setStringAttribute("/","slurm_job_id",env("SLURM_JOB_ID"));
}


void LaphH5Layout::writeCompleteness(HDF5Handler& h5, uint64_t expected, uint64_t missing)
{
 h5.setIntAttribute("/","n_expected_records",int64_t(expected));
 h5.setIntAttribute("/","n_missing_records",int64_t(missing));
 h5.setBoolAttribute("/","complete",missing==0);
 h5.setStringAttribute("/","written_at",writtenAt());
}


void LaphH5Layout::writePrecisionAndExtents(HDF5Handler& h5, const std::string& precision)
{
 const vector<int>& ext=LayoutInfo::getLattExtents();
 h5.setStringAttribute("/","precision",precision);
 h5.setIntArrayAttribute("/","extents_xyzt",vector<int64_t>(ext.begin(),ext.end()));
}


// *************************************************************************************************************
// *                                                                                                           *
// *   File names                                                                                              *
// *                                                                                                           *
// *************************************************************************************************************

namespace {

bool ends_with(const string& s, const string& suffix)
{
 return (s.size()>=suffix.size())&&(s.compare(s.size()-suffix.size(),suffix.size(),suffix)==0);
}

  // Replaces every "{key}" of "text" by "value".
string replace_all(string text, const string& key, const string& value)
{
 size_t pos=0;
 while ((pos=text.find(key,pos))!=string::npos){
    text.replace(pos,key.size(),value);
    pos+=value.size();}
 return text;
}

}


std::string LaphH5Layout::fileName(const std::string& name)
{
    // an empty name, or one ending in '/' (a folder, not a file), is left as it is, so that the caller's checks
    // report it, instead of creating a hidden file ".h5" in that folder
 if (name.empty()||(name.back()=='/')) return name;
 if (ends_with(name,".h5")||ends_with(name,".hdf5")) return name;
 return name+".h5";
}


void LaphH5Layout::checkStub(const std::string& stub, bool pairs, const std::string& where)
{
 if (stub.empty()){
    errorLaph(make_strf("%s: the file stub is empty",where));}
    // every "{...}" must be one of the known placeholders
 size_t pos=0;
 while ((pos=stub.find('{',pos))!=string::npos){
    size_t close=stub.find('}',pos);
    if (close==string::npos){
       errorLaph(make_str(where,": the file stub ",stub," has a '{' without '}'"));}
    string key=stub.substr(pos,close-pos+1);
    if ((key!="{tsrc}")&&((key!="{tsnk}")||(!pairs))){
       errorLaph(make_str(where,": the file stub ",stub," has the placeholder ",key,
                          (pairs)?", but only {tsrc} and {tsnk} are known":", but only {tsrc} is known here"));}
    pos=close+1;}
}


std::string LaphH5Layout::fill_in(const std::string& stub, int tsrc, int tsnk, bool pairs)
{
 checkStub(stub,pairs,"LaphH5Layout::fileName");
 bool has_tsrc=(stub.find("{tsrc}")!=string::npos);
 bool has_tsnk=(stub.find("{tsnk}")!=string::npos);
 string name=stub;
 if (has_tsrc||has_tsnk){
       // a template: the placeholders it has are replaced; a time without placeholder is appended
    name=replace_all(name,"{tsrc}",make_string(tsrc));
    if (pairs) name=replace_all(name,"{tsnk}",make_string(tsnk));
    string missing;
    if (!has_tsrc) missing+="_tsrc"+make_string(tsrc);
    if (pairs&&(!has_tsnk)) missing+="_tsnk"+make_string(tsnk);
    if (!missing.empty()){
       string ext=(ends_with(name,".h5"))?".h5":((ends_with(name,".hdf5"))?".hdf5":"");
       name=name.substr(0,name.size()-ext.size())+missing+ext;}}
 else{
       // no placeholder: the times are appended, before the extension if the stub has one
    string ext=(ends_with(name,".h5"))?".h5":((ends_with(name,".hdf5"))?".hdf5":"");
    name=name.substr(0,name.size()-ext.size())+"_tsrc"+make_string(tsrc);
    if (pairs) name+="_tsnk"+make_string(tsnk);
    name+=ext;}
 return fileName(name);
}


std::string LaphH5Layout::fileName(const std::string& stub, int tsrc)
{
 return fill_in(stub,tsrc,0,false);
}


std::string LaphH5Layout::fileName(const std::string& stub, int tsrc, int tsnk)
{
 return fill_in(stub,tsrc,tsnk,true);
}


// *************************************************************************************************************
}
