// ==================================================
// Includes
// ==================================================

#include <boost/interprocess/managed_shared_memory.hpp> // shared memory

#include "vtk_helpers.h"

// ==================================================
// main Function
// ==================================================

int main(int argc, char *argv[])
{
    std::string outputName       = argv[1];
    std::string workingDirectory = argv[2];
    std::string meshFileName     = argv[3];

    // ---- get access to the shared memory established in python ----
    boost::interprocess::managed_shared_memory shm(boost::interprocess::open_only, "RendererSharedMemory");

    auto sharedMemoryObjectParametersInt = shm.find<int>("sharedMemoryParametersInt");
    int* sharedMemoryParametersInt = sharedMemoryObjectParametersInt.first;

    vtkParameters parameters(sharedMemoryParametersInt);

    boost::interprocess::shared_memory_object::remove("RendererSharedMemory");

    // ---- starting VTK pipeline
    VtkPipeline vtkPipe(workingDirectory + "/" + meshFileName,workingDirectory + "/" + outputName, parameters);

    vtkPipe.createSkalarFieldPlot(parameters);
    vtkPipe.createBoundaryGroupPlot(parameters);

    if (parameters.timestamp == -2) // write animation to video
    {
        // optional 4th argument: name of the video file, relative to the working directory or absolute
        const std::string videoName = (argc > 4) ? argv[4] : "videoOutput";

        vtkPipe.writeVideo(resolveVideoPath(workingDirectory, videoName), parameters);
    }
    else
    {
        vtkPipe.startInteractivePlot();
    }
}