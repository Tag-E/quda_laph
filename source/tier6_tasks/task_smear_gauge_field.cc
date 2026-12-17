#include "tier6_tasks/tasks.h"
#include "tier5_handlers/gluon_smearing_handler.h"
#include "tier1_infrastructure/stop_watch.h"
#include "tier1_infrastructure/laph_stdio.h"   // printLaph, errorLaph, make_str, make_strf
#include "tier1_infrastructure/utils.h"        // fileExists, tidyNameOfFile, isPrimaryRank

using namespace std;

namespace LaphEnv {


// *********************************************************************************
// *                                                                               *
// *   Task to compute the smeared gauge field with stout link smearing and        *
// *   optionially write to file. The gauge field will be stored in HostGlobal.    *
// *   The input XML is expected to have the following form:                       *
// *                                                                               *
// *   <Task>                                                                      *
// *      <Name>SMEAR_GAUGE_FIELD</Name>                                           *
// *      <GaugeConfigurationInfo>                                                 *
// *         <EnsembleName>CLS_A653</EnsembleName>                                 *
// *         <FileFormat>CERN</FileFormat>                                         *
// *         <ConfigType>WilsonImproved</ConfigType>                               *
// *         <FileName>/path/cls21_A653_r000/cfgs/A653r000n1</FileName>            *
// *         <ConfigNumber>1</ConfigNumber>                                        *
// *      </GaugeConfigurationInfo>                                                *
// *      <GluonStoutSmearingInfo>                                                 *
// *         <LinkIterations>20</LinkIterations>                                   *
// *         <LinkStapleWeight>0.1</LinkStapleWeight>                              *
// *      </GluonStoutSmearingInfo>                                                *
// *      <SmearedGaugeFileName>smg_field</SmearedGaugeFileName> (see below)       *
// *      <RemoveUnsmearedGaugeField/>   (optional, see below)                     *
// *   </Task>                                                                     *
// *                                                                               *
// *   If the tag <SmearedGaugeFileName> is set, then the smeared gauge field is   *
// *   written out to file: an HDF5 file (".h5" appended to the name if missing),  *
// *   dataset gauge (4, T, Lz, Ly, Lx, 3, 3) (wiki/Output-files.md).  In any      *
// *   case, the smeared gauge field is returned in HostGlobal.                    *
// *                                                                               *
// *   The smeared gauge remains in the gpu device memory after this task.         * 
// *                                                                               *
// *   If <RemoveUnsmearedGaugeField/> is present, the unsmeared gauge field is    *
// *   removed from the gpu device and from HostGlobal after the smearing, to      *
// *   free memory.  Later tasks that need it read it again from file.  Without    *
// *   the tag, the unsmeared gauge field stays on the host and on the device.     *
// *                                                                               *
// *********************************************************************************
	

//reads GaugeConfigurationInfo and GluonStoutSmearingInfo from `xmltask`;
//computes the stout-smeared gauge field and places it in HostGlobal 
void doSmearGaugeField(XMLHandler& xmltask)
{

 // build info classes from xmltask, and read the optional output filename //

 GaugeConfigurationInfo gaugeinfo(xmltask);
 GluonSmearingInfo smear(xmltask);
 string smeared_filename;
 xmlreadif(xmltask,"SmearedGaugeFileName",smeared_filename,"SMEAR_GAUGE_FIELD");
    // <RemoveUnsmearedGaugeField/> (upstream cd1b5e7): a flag, read by its presence (xml_tag_count counts the
    // elements of that name in the task)
 bool remove_unsmeared=(xml_tag_count(xmltask,"RemoveUnsmearedGaugeField")>0);

 // print banner and info-class summaries to stdout //

 printLaph("\n");
 printLaph(" ***********************************************************");
 printLaph(" *                                                         *");
 printLaph(" *   Laph Task:   Stout smear the gauge field and write    *");
 printLaph(" *                to file or the HostGlobal                *");
 printLaph(" *                                                         *");
 printLaph(" ***********************************************************\n\n");
 printLaph(make_strf("%s",gaugeinfo.output()));
 printLaph(make_strf("\n%s\n",smear.output()));
 if (remove_unsmeared){
    printLaph("The unsmeared gauge field will be removed from the device and host afterwards\n");}

    // create the handler in write mode

 StopWatch outer; outer.start();
 GluonSmearingHandler G(smear,gaugeinfo,smeared_filename,false);

    //  Compute the stout-smeared gauge field, place in the HostGlobal,
    //  optionally write to file. Leaves the smeared gauge 
    //  on the gpu device. 

 G.computeSmearedGaugeField(remove_unsmeared);

 // stop timer and report total time + success to stdout //

 outer.stop();
 printLaph(make_strf("SMEAR_GAUGE_FIELD task: total time = %g seconds",
           outer.getTimeInSeconds()));
 printLaph("SMEAR_GAUGE_FIELD task: ran successfully\n");
} 

// ******************************************************************
}
