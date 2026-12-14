// ==================================================
// Includes
// ==================================================
#include <vtkSmartPointer.h>
#include <vtkPoints.h>
#include <vtkTriangle.h>
#include <vtkQuad.h>
#include <vtkTetra.h>
#include <vtkHexahedron.h>
#include <vtkUnstructuredGrid.h>
#include <vtkDoubleArray.h>
#include <vtkPointData.h>
#include <vtkDataSetMapper.h>
#include <vtkActor.h>
#include <vtkRenderer.h>
#include <vtkRenderWindow.h>
#include <vtkRenderWindowInteractor.h>
#include <vtkProperty.h>
#include <vtkLookupTable.h>
#include <vtkScalarBarActor.h>
#include <vtkTextProperty.h>
#include <vtkLine.h>
#include <vtkCellData.h>
#include <vtkLegendBoxActor.h>
#include <vtkPolyData.h>
#include <vtkLineSource.h>
#include <vtkTextActor.h>
#include <vtkCoordinate.h>
#include <vtkWindowToImageFilter.h>
#include <vtkImageData.h>
#include <vtkActorCollection.h>
#include <vtkOggTheoraWriter.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <fstream>
#include <iostream>
#include <string>
#include <sstream>
#include <iomanip>
#include <memory>

#include "mesh_module.h"

struct vtkParameters 
{
    const bool isBoundaryElementPlot;
    const bool isBoundaryGroupPlot;
    const bool isUpdatedLagrangePlot;
    const bool hasMeshEdges;
    const int  timestamp;
    const int  skalarFieldVariable;
    const double fps;
    const int titleID;
    const int dpi;

    vtkParameters(const int* sharedMemoryParameters)
        : isBoundaryElementPlot(sharedMemoryParameters[0])
        , isBoundaryGroupPlot(sharedMemoryParameters[1])
        , isUpdatedLagrangePlot(sharedMemoryParameters[2])
        , hasMeshEdges(sharedMemoryParameters[3])
        , timestamp(sharedMemoryParameters[4])
        , skalarFieldVariable(sharedMemoryParameters[5])
        , fps(sharedMemoryParameters[6])
        , titleID(sharedMemoryParameters[7])
        , dpi(sharedMemoryParameters[8])
    {}
};


// Path of the video file without extension: relative names are resolved against the
// working directory, absolute paths are kept. A given .mp4/.ogv/.avi extension is
// removed because writeVideo() adds the extension of the codec that is actually used.
inline std::string resolveVideoPath(const std::string& workingDirectory, std::string videoName)
{
    if (videoName.empty())
    {
        videoName = "videoOutput";
    }

    for (const std::string extension : {".mp4", ".ogv", ".avi"})
    {
        if (videoName.size() > extension.size() &&
            videoName.compare(videoName.size() - extension.size(), extension.size(), extension) == 0)
        {
            videoName.erase(videoName.size() - extension.size());
            break;
        }
    }

    return (videoName.front() == '/') ? videoName : workingDirectory + "/" + videoName;
}

class AnimationCallback : public vtkCommand
{
public:
    static AnimationCallback* New()
    {
        return new AnimationCallback;
    }

    std::ifstream* file = nullptr;
    vtkDoubleArray* solution;
    vtkRenderWindow* renderWindow;
    vtkTextActor* timeText;
    vtkPoints* points;  

    int numOfNodes;
    int numOfVariables;
    int numOfCoords = 0; 
    int currentTimeStep = 1;
    int skalarFieldVariable;
    int numOfTimeSteps;
    double frequency;
    std::vector<double> coords;

    void Execute(vtkObject* caller, unsigned long eventId, void*) override
    {
        if (eventId != vtkCommand::TimerEvent)
        {
            return;
        }

        loadTimeStep(currentTimeStep);

        renderWindow->Render();  // Re-render

        currentTimeStep++;

        if (currentTimeStep >= numOfTimeSteps)
        {
            currentTimeStep = 0; // loop animation
            file->clear();
        }
    }

    // Loads mesh coordinates (updated Lagrange), skalar field and time label of
    // the given time step into the VTK pipeline. Rendering is left to the caller.
    void loadTimeStep(int timeStep)
    {
        if (numOfCoords != 0)
        {
            updateMesh(timeStep);
        }

        updateSkalarField(timeStep);

        // plot current time
        double physicalTime = timeStep / frequency;
        std::ostringstream ss;
        ss << "t = " << std::fixed << std::setprecision(3) << physicalTime;

        timeText->SetInput(ss.str().c_str());
        int* winSize = renderWindow->GetSize();
        timeText->SetPosition(winSize[0] / 2, 20 * renderWindow->GetDPI() / 72); // centered, 20 px (at 72 dpi) from bottom
    }

private:

    void updateSkalarField(int timeStep)
    {
        int startPos = 4 + (timeStep * (numOfVariables) + numOfCoords + skalarFieldVariable) * numOfNodes;

        file->seekg(startPos * sizeof(double), std::ios::beg);
        file->read(reinterpret_cast<char*>(solution->GetPointer(0)),numOfNodes * sizeof(double));

        solution->Modified();    // Tell VTK data changed
    }

    void updateMesh(int timeStep)
    {
        int startPos;

        startPos = 4 + (timeStep * (numOfVariables)) * numOfNodes ;
        file->seekg(startPos * sizeof(double), std::ios::beg);
        file->read(reinterpret_cast<char*>(coords.data()), numOfCoords*numOfNodes * sizeof(double));

        for (int i = 0; i < numOfNodes; i++)
        {
            points->SetPoint(i, coords[i], coords[i+numOfNodes], coords[i+2*numOfNodes]);
        }

        points->Modified();
    }
};

// Video setup window: pressing Enter confirms the current camera position and
// window size and leaves the interactor loop.
class VideoSetupCallback : public vtkCommand
{
public:
    static VideoSetupCallback* New()
    {
        return new VideoSetupCallback;
    }

    bool confirmed = false;

    void Execute(vtkObject* caller, unsigned long eventId, void*) override
    {
        if (eventId != vtkCommand::KeyPressEvent)
        {
            return;
        }

        auto* interactor = static_cast<vtkRenderWindowInteractor*>(caller);
        const char* key = interactor->GetKeySym();

        if (key != nullptr && (std::string(key) == "Return" || std::string(key) == "KP_Enter"))
        {
            confirmed = true;
            interactor->TerminateApp();
        }
    }
};

class VtkPipeline
{
private:
    // Attributes
    vtkSmartPointer<vtkRenderer> renderer;
    vtkSmartPointer<vtkRenderWindowInteractor> interactor;
    vtkSmartPointer<vtkRenderWindow> window;
    vtkSmartPointer<vtkPoints> points;
    vtkSmartPointer<vtkUnstructuredGrid> grid;
    vtkSmartPointer<AnimationCallback> animationCallback;
    std::unique_ptr<std::ifstream> outputFile;
    std::unique_ptr<Mesh> mesh;
    const std::size_t sizeDouble = sizeof(double);
    const std::vector<std::string> titleIDStrings = {"Temperature\n",  
                                                     "xx-Stress\n",
                                                     "yy-Stress\n", 
                                                     "zz-Stress\n",
                                                     "yz-Stress\n", 
                                                     "xz-Stress\n",
                                                     "xy-Stress\n",
                                                     "von Mises Stress\n"};

    // Methods
    void parseElementsToGrid(int iStart, int iEnd);

public:

    VtkPipeline(std::string meshFile, std::string outputFile, const vtkParameters parameters);
    void createSkalarFieldPlot(const vtkParameters parameters);
    void createBoundaryGroupPlot(const vtkParameters parameters);
    void startInteractivePlot();
    void writeVideo(const std::string& videoFilePath, const vtkParameters parameters);
};

VtkPipeline::VtkPipeline(std::string meshFilePath, std::string outputFilePath, const vtkParameters parameters)
{
    renderer = vtkSmartPointer<vtkRenderer>::New();
    renderer->SetBackground(1.0, 1.0, 1.0);

    interactor = vtkSmartPointer<vtkRenderWindowInteractor>::New();
 
    window = vtkSmartPointer<vtkRenderWindow>::New();
    window->SetSize(800, 600);

    animationCallback = vtkSmartPointer<AnimationCallback>::New();
    animationCallback->renderWindow = window;

    // ---- Opening FEM Output File ----
    outputFile = std::make_unique<std::ifstream>(outputFilePath, std::ios::binary);

    // ---- Load Mesh ----
    mesh = std::make_unique<Mesh>(meshFilePath);

    // ---- Read initial mesh points ----
    points = vtkSmartPointer<vtkPoints>::New();
    for (int i = 0; i<mesh->numOfNodes; i++)
    {
        points->InsertNextPoint(mesh->nodeCoordinates[i][0], mesh->nodeCoordinates[i][1], mesh->nodeCoordinates[i][2]);
    }

    // ---- create unstructured grid
    grid = vtkSmartPointer<vtkUnstructuredGrid>::New();
    grid->SetPoints(points);

    if (parameters.isBoundaryElementPlot == true) // only boundary elements
    {
        parseElementsToGrid(0, mesh->numOfBoundaryElements); 
    }
    else // only inner elements
    {
        parseElementsToGrid(mesh->numOfBoundaryElements, mesh->numOfElements); 
    }
}

void VtkPipeline::parseElementsToGrid(int iStart, int iEnd)
{
    auto line  = vtkSmartPointer<vtkLine>::New();
    auto tri   = vtkSmartPointer<vtkTriangle>::New();
    auto quad  = vtkSmartPointer<vtkQuad>::New();
    auto tetra = vtkSmartPointer<vtkTetra>::New();
    auto hex   = vtkSmartPointer<vtkHexahedron>::New();

    for (int i = iStart; i<iEnd; i++)
    {
        switch(mesh->elements[i].type)
        {
            case 0: // 2-node line
            {
                line->GetPointIds()->SetId(0, mesh->elements[i].nodeSet[0]);
                line->GetPointIds()->SetId(1, mesh->elements[i].nodeSet[1]);

                grid->InsertNextCell(line->GetCellType(), line->GetPointIds());
                break;
            }
            case 1: // 3-node triangle
            {
                tri->GetPointIds()->SetId(0, mesh->elements[i].nodeSet[0]);
                tri->GetPointIds()->SetId(1, mesh->elements[i].nodeSet[1]);
                tri->GetPointIds()->SetId(2, mesh->elements[i].nodeSet[2]);

                grid->InsertNextCell(tri->GetCellType(), tri->GetPointIds());
                break;
            }
            case 2: // 4-node quadrangle
            {
                quad->GetPointIds()->SetId(0, mesh->elements[i].nodeSet[0]);
                quad->GetPointIds()->SetId(1, mesh->elements[i].nodeSet[1]);
                quad->GetPointIds()->SetId(2, mesh->elements[i].nodeSet[2]);
                quad->GetPointIds()->SetId(3, mesh->elements[i].nodeSet[3]);

                grid->InsertNextCell(quad->GetCellType(), quad->GetPointIds());
                break;
            }
            case 3: // 4-node tetrahedron
            {
                tetra->GetPointIds()->SetId(0, mesh->elements[i].nodeSet[0]);
                tetra->GetPointIds()->SetId(1, mesh->elements[i].nodeSet[1]);
                tetra->GetPointIds()->SetId(2, mesh->elements[i].nodeSet[2]);
                tetra->GetPointIds()->SetId(3, mesh->elements[i].nodeSet[3]);

                grid->InsertNextCell(tetra->GetCellType(), tetra->GetPointIds());
                break;
            }
            case 4: // 8-node hexahedron
            {
                hex->GetPointIds()->SetId(0, mesh->elements[i].nodeSet[0]);
                hex->GetPointIds()->SetId(1, mesh->elements[i].nodeSet[1]);
                hex->GetPointIds()->SetId(2, mesh->elements[i].nodeSet[2]);
                hex->GetPointIds()->SetId(3, mesh->elements[i].nodeSet[3]);
                hex->GetPointIds()->SetId(4, mesh->elements[i].nodeSet[4]);
                hex->GetPointIds()->SetId(5, mesh->elements[i].nodeSet[5]);
                hex->GetPointIds()->SetId(6, mesh->elements[i].nodeSet[6]);
                hex->GetPointIds()->SetId(7, mesh->elements[i].nodeSet[7]);

                grid->InsertNextCell(hex->GetCellType(), hex->GetPointIds());
                break;
            }
        }
    }
}


void VtkPipeline::createSkalarFieldPlot(const vtkParameters parameters)
{
    if (parameters.skalarFieldVariable == -1)
    {
        return;
    }

    auto actor  = vtkSmartPointer<vtkActor>::New();
    auto mapper = vtkSmartPointer<vtkDataSetMapper>::New();

    mapper->SetInputData(grid);

    if (parameters.hasMeshEdges == true) // show mesh edges
    {
        actor->GetProperty()->EdgeVisibilityOn();
        actor->GetProperty()->SetLineWidth(0.5);
    }

    // ---- reading header from output file ----
    double value;

    outputFile->read(reinterpret_cast<char*>(&value), sizeDouble);
    const int numOfVariables = value;
    outputFile->read(reinterpret_cast<char*>(&value), sizeDouble);
    const int numOfNodes = value;
    outputFile->read(reinterpret_cast<char*>(&value), sizeDouble);
    const int numOfTimeSteps = value;
    outputFile->read(reinterpret_cast<char*>(&value), sizeDouble);
    const double frequency = value;

    std::vector<double> valuesMaxMin(numOfVariables*2);
    outputFile->seekg((numOfNodes*numOfTimeSteps*numOfVariables+4)*sizeDouble, std::ios::beg);
    outputFile->read(reinterpret_cast<char*>(valuesMaxMin.data()),numOfVariables*2 * sizeDouble);

    int startPos; // Position where the data begins
    int numOfCoords = 0;

    if (parameters.timestamp >= 0) // static plot
    {
        if (parameters.isUpdatedLagrangePlot == true)
        {
            numOfCoords = 3;
            std::vector<double> coords(3*numOfNodes);
            if (mesh->dimension == 2) // only 2d elements
            {
                numOfCoords = 2;
                std::fill(coords.begin()+2*numOfNodes, coords.end(), 0.0);
            }

            startPos = 4 + (parameters.timestamp * (numOfVariables)) * numOfNodes ;
            outputFile->seekg(startPos * sizeof(double), std::ios::beg);
            outputFile->read(reinterpret_cast<char*>(coords.data()), numOfCoords*numOfNodes * sizeof(double));

            for (int i = 0; i < numOfNodes; i++)
            {
                points->SetPoint(i, coords[i], coords[i+numOfNodes], coords[i+2*numOfNodes]);
            }

           points->Modified();
        }
        startPos = 4 + (parameters.timestamp * (numOfVariables) + numOfCoords + parameters.skalarFieldVariable) * numOfNodes; // for skalar field
    }
    else // animation or video starting with first timestep
    {
        if (parameters.isUpdatedLagrangePlot == true)
        {
            numOfCoords = 3;
            if (mesh->dimension == 2) // only 2d elements
            {
                numOfCoords = 2;
            }
        }
        startPos = 4 + (numOfCoords + parameters.skalarFieldVariable) * numOfNodes; // for skalar field;
    }
    outputFile->seekg(startPos*sizeDouble, std::ios::beg);

    auto solution = vtkSmartPointer<vtkDoubleArray>::New();
    solution->SetName("Pressure");
    solution->SetNumberOfComponents(1);
    solution->SetNumberOfTuples(numOfNodes);
    outputFile->read(reinterpret_cast<char*>(solution->GetPointer(0)), numOfNodes * sizeDouble);

    grid->GetPointData()->SetScalars(solution);

    // ---- Create Lookup Table for the Skalar field ----
    auto lut = vtkSmartPointer<vtkLookupTable>::New();
    lut->SetNumberOfTableValues(256);
    lut->SetRange(
        valuesMaxMin[numOfVariables + numOfCoords + parameters.skalarFieldVariable],
        valuesMaxMin[numOfCoords + parameters.skalarFieldVariable]);
    lut->SetHueRange(0.667, 0.0); // blue -> red
    lut->Build();

    // --- Connect Skalar field and Lookup Table to the mapper object
    mapper->SetLookupTable(lut);
    mapper->SetScalarRange(lut->GetRange());
    mapper->ScalarVisibilityOn();

    // ---- Create Colorbar for the skalar field ----
    auto scalarBar = vtkSmartPointer<vtkScalarBarActor>::New();
    scalarBar->SetLookupTable(lut);
    scalarBar->SetTitle(titleIDStrings[parameters.titleID].c_str());
    scalarBar->SetNumberOfLabels(5);

    // Text styling
    scalarBar->GetTitleTextProperty()->SetFontSize(16);
    scalarBar->GetLabelTextProperty()->SetFontSize(14);

    // Positioning (right side)
    scalarBar->SetPosition(0.85, 0.1); // normalized viewport coordinates
    scalarBar->SetWidth(0.1);
    scalarBar->SetHeight(0.8);

    // Text color (RGB in range [0,1])
    scalarBar->GetTitleTextProperty()->SetColor(0.0, 0.0, 0.0); // black
    scalarBar->GetLabelTextProperty()->SetColor(0.0, 0.0, 0.0); // blac

    // Add to renderer
    renderer->AddActor(scalarBar);

    // setting up text actor to display the current time
    auto timeText = vtkSmartPointer<vtkTextActor>::New();
    timeText->GetTextProperty()->SetJustificationToCentered();   // horizontal center
    timeText->GetTextProperty()->SetVerticalJustificationToBottom(); // vertical position uses bottom
    timeText->GetTextProperty()->SetFontSize(20);
    timeText->GetTextProperty()->SetColor(0.0, 0.0, 0.0); // black
    timeText->GetTextProperty()->BoldOn();

    int* winSize = window->GetSize();
    timeText->SetPosition(winSize[0] / 2, 20); // centered, 20 px from bottom

    renderer->AddActor(timeText); // AddActor works for vtkTextActor

    if (parameters.timestamp < 0) // play animation (-1) or write video (-2)
    {
        timeText->SetInput("t = 0.000");

        animationCallback->file                = outputFile.get();
        animationCallback->solution            = solution;
        animationCallback->numOfNodes          = numOfNodes;
        animationCallback->numOfVariables      = numOfVariables;
        animationCallback->skalarFieldVariable = parameters.skalarFieldVariable;
        animationCallback->numOfTimeSteps      = numOfTimeSteps;
        animationCallback->timeText            = timeText;
        animationCallback->frequency           = frequency;

        if (parameters.isUpdatedLagrangePlot == true)
        {
            animationCallback->coords.resize(3*numOfNodes);
            animationCallback->numOfCoords = 3;
            animationCallback->points = points;

            if (mesh->dimension == 2) // only 2d elements
            {
                 animationCallback->numOfCoords = 2;
                 std::fill(animationCallback->coords.begin()+2*numOfNodes, animationCallback->coords.end(), 0.0);
            }
        }

        if (parameters.timestamp == -1) // the video (-2) is driven frame by frame in writeVideo()
        {
            interactor->AddObserver(vtkCommand::TimerEvent, animationCallback);
            double msPerFrame = 1000/parameters.fps;
            interactor->CreateRepeatingTimer(msPerFrame); //  ms per frame
        }
    }

    actor->SetMapper(mapper);
    renderer->AddActor(actor);
}

void VtkPipeline::createBoundaryGroupPlot(const vtkParameters parameters)
{
    if (parameters.isBoundaryGroupPlot == false)
    {
        return;
    }
    // Array storing boundary group ID per line
    auto boundaryGroupArray = vtkSmartPointer<vtkIntArray>::New();
    boundaryGroupArray->SetName("BoundaryGroup");
    boundaryGroupArray->SetNumberOfComponents(1);

    for (int i = 0; i < mesh->numOfBoundaryElements; i++)
    {
        for (int j=0; j<mesh->numOfBoundaries+1;j++)
        {
            if (mesh->elements[i].id == mesh->physicalTags[j].id)
            {
                boundaryGroupArray->InsertNextValue(j);
            }
        }
    }

    grid->GetCellData()->SetScalars(boundaryGroupArray);

    // ---- Create Lookup Table for boundary groups ----
    auto lut = vtkSmartPointer<vtkLookupTable>::New();
    lut->SetNumberOfTableValues(10);
    lut->SetTableValue(0, 0.90, 0.10, 0.14, 1.0); // bright red
    lut->SetTableValue(1, 0.20, 0.63, 0.17, 1.0); // green
    lut->SetTableValue(2, 0.12, 0.47, 0.71, 1.0); // blue
    lut->SetTableValue(3, 1.00, 0.50, 0.00, 1.0); // orange
    lut->SetTableValue(4, 0.65, 0.34, 0.16, 1.0); // brown
    lut->SetTableValue(5, 0.80, 0.60, 0.70, 1.0); // pink/magenta
    lut->SetTableValue(6, 0.60, 0.80, 0.20, 1.0); // lime green
    lut->SetTableValue(7, 0.55, 0.35, 0.85, 1.0); // purple
    lut->SetTableValue(8, 0.98, 0.98, 0.20, 1.0); // yellow
    lut->SetTableValue(9, 0.00, 0.75, 0.75, 1.0); // cyan/turquoise
    lut->SetRange(0, mesh->numOfBoundaries - 1);
    lut->Build();

    auto mapper = vtkSmartPointer<vtkDataSetMapper>::New();
    mapper->SetInputData(grid);
    mapper->SetLookupTable(lut);
    mapper->SetScalarModeToUseCellData(); // IMPORTANT
    mapper->ScalarVisibilityOn();
    mapper->SetScalarRange(0, mesh->numOfBoundaries - 1);

    auto actor = vtkSmartPointer<vtkActor>::New();
    actor->SetMapper(mapper);
    actor->GetProperty()->SetLineWidth(4.0);
    renderer->AddActor(actor);

    // ---- legend for the boundary elements ----
    auto legend = vtkSmartPointer<vtkLegendBoxActor>::New();
    legend->SetNumberOfEntries(mesh->numOfBoundaries);
    legend->SetPosition(0.02, 0.75);
    legend->SetWidth(0.25);
    legend->SetHeight(0.1);

    for (int i = 0; i < mesh->numOfBoundaries; i++)
    {
        auto pointsRectangle = vtkSmartPointer<vtkPoints>::New();
        pointsRectangle->InsertNextPoint(0.0, 0.0, 0.0);
        pointsRectangle->InsertNextPoint(4.0, 0.0, 0.0);
        pointsRectangle->InsertNextPoint(4.0, 1.0, 0.0);
        pointsRectangle->InsertNextPoint(0.0, 1.0, 0.0);

        auto polys = vtkSmartPointer<vtkCellArray>::New();
        polys->InsertNextCell(4);
        polys->InsertCellPoint(0);
        polys->InsertCellPoint(1);
        polys->InsertCellPoint(2);
        polys->InsertCellPoint(3);

        auto polyData = vtkSmartPointer<vtkPolyData>::New();
        polyData->SetPoints(pointsRectangle);
        polyData->SetPolys(polys);

        double color[3];
        lut->GetColor(i, color);

        legend->SetEntry(i, polyData, (mesh->physicalTags[i].name + " " + std::to_string(mesh->physicalTags[i].id)).c_str(), color);
    }
    renderer->AddActor(legend);
}

void VtkPipeline::startInteractivePlot()
{
    window->AddRenderer(renderer);
    interactor->SetRenderWindow(window);
    window->Render();
    renderer->ResetCamera();
    interactor->Start();
}

void VtkPipeline::writeVideo(const std::string& videoFilePath, const vtkParameters parameters)
{
    if (animationCallback->file == nullptr)
    {
        std::cerr << "femplot: no skalar field available, video can not be written" << std::endl;
        return;
    }

    // ---- Step 1: setup window showing the initial state ----
    // The user adjusts camera and window size, then confirms with Enter.
    window->AddRenderer(renderer);
    window->SetWindowName("FEMplot video setup - adjust camera and window size, then press Enter");
    interactor->SetRenderWindow(window);

    auto setupCallback = vtkSmartPointer<VideoSetupCallback>::New();
    interactor->AddObserver(vtkCommand::KeyPressEvent, setupCallback, 1.0);

    window->Render();
    renderer->ResetCamera();
    window->Render();

    std::cout << "Adjust camera and window size in the render window, then press Enter to start recording" << std::endl;
    interactor->Start(); // returns when Enter was pressed or the window was closed

    if (setupCallback->confirmed == false)
    {
        std::cout << "Video setup window closed, no video written" << std::endl;
        return;
    }

    // ---- Step 2: close the window and render the frames offscreen ----
    interactor->RemoveObserver(setupCallback);

    // Scale the window chosen by the user by dpi/72 (72 dpi is VTK's default, i.e.
    // what the setup window showed). VTK scales font sizes with the window DPI, so
    // the video looks like the setup window, only with a higher resolution.
    const double scale = std::max(1, parameters.dpi) / 72.0;
    int* setupSize = window->GetSize();
    const int videoWidth  = std::max(2, static_cast<int>(std::lround(setupSize[0] * scale)));
    const int videoHeight = std::max(2, static_cast<int>(std::lround(setupSize[1] * scale)));

    window->SetOffScreenRendering(1); // hides the window, rendering continues in offscreen buffers
    window->SetDPI(std::max(1, parameters.dpi));
    window->SetSize(videoWidth, videoHeight);

    // line widths (mesh edges, boundary lines) are given in pixels -> scale them too
    vtkActorCollection* actors = renderer->GetActors();
    actors->InitTraversal();
    while (vtkActor* actor = actors->GetNextActor())
    {
        actor->GetProperty()->SetLineWidth(actor->GetProperty()->GetLineWidth() * scale);
    }

    auto windowToImage = vtkSmartPointer<vtkWindowToImageFilter>::New();
    windowToImage->SetInput(window);
    windowToImage->SetInputBufferTypeToRGB();
    windowToImage->ReadFrontBufferOff(); // re-render and read the back buffer for every frame

    const int numOfTimeSteps = animationCallback->numOfTimeSteps;
    const int fps = std::max(1, static_cast<int>(parameters.fps));

    // render the first frame to get the final frame size
    animationCallback->loadTimeStep(0);
    windowToImage->Update();
    int* dims = windowToImage->GetOutput()->GetDimensions();
    const int width  = dims[0];
    const int height = dims[1];

    // progress output in the same format as the solvers: 0%, 10%, ..., 100%
    int nextPercentage = 0;
    auto reportProgress = [&](int framesWritten)
    {
        const int percentage = (framesWritten * 100) / std::max(1, numOfTimeSteps);
        while (nextPercentage <= percentage)
        {
            std::cout << nextPercentage << "%" << std::endl;
            nextPercentage += 10;
        }
    };

    // ---- Step 3: encode ----
    // Preferred: pipe raw RGB frames into ffmpeg -> H.264 mp4 (plays everywhere).
    // Fallback if ffmpeg is not installed: VTK's built-in Ogg Theora writer (.ogv).
    if (std::system("ffmpeg -version > /dev/null 2>&1") == 0)
    {
        const std::string videoFile = videoFilePath + ".mp4";
        std::ostringstream cmd;
        cmd << "ffmpeg -y -loglevel error"
            << " -f rawvideo -pix_fmt rgb24 -s " << width << "x" << height << " -r " << fps << " -i -"
            << " -vf \"vflip,crop=trunc(iw/2)*2:trunc(ih/2)*2\"" // VTK images are bottom-up; H.264 needs even sizes
            << " -c:v libx264 -preset medium -crf 18 -pix_fmt yuv420p -movflags +faststart"
            << " \"" << videoFile << "\"";

        std::cout << "Writing " << numOfTimeSteps << " frames (" << width << "x" << height
                  << " px, " << fps << " fps) to " << videoFile << std::endl;
        reportProgress(0);

        FILE* ffmpeg = popen(cmd.str().c_str(), "w");
        if (ffmpeg == nullptr)
        {
            std::cerr << "femplot: could not start ffmpeg" << std::endl;
            window->Finalize();
            return;
        }

        const std::size_t frameBytes = static_cast<std::size_t>(width) * height * 3;
        bool writeError = false;

        for (int timeStep = 0; timeStep < numOfTimeSteps && !writeError; timeStep++)
        {
            if (timeStep > 0) // frame 0 is already rendered
            {
                animationCallback->loadTimeStep(timeStep);
                windowToImage->Modified();
                windowToImage->Update();
            }
            auto* pixels = static_cast<unsigned char*>(windowToImage->GetOutput()->GetScalarPointer());
            writeError = std::fwrite(pixels, 1, frameBytes, ffmpeg) != frameBytes;
            reportProgress(timeStep + 1);
        }

        const int status = pclose(ffmpeg);
        if (writeError || status != 0)
        {
            std::cerr << "femplot: ffmpeg failed to write the video" << std::endl;
        }
        else
        {
            std::cout << "Video written to " << videoFile << std::endl;
        }
    }
    else
    {
        const std::string videoFile = videoFilePath + ".ogv";

        auto videoWriter = vtkSmartPointer<vtkOggTheoraWriter>::New();
        videoWriter->SetInputConnection(windowToImage->GetOutputPort());
        videoWriter->SetFileName(videoFile.c_str());
        videoWriter->SetRate(fps);
        videoWriter->SetQuality(2); // highest quality
        videoWriter->SetSubsampling(0); // 4:4:4, no restriction to even window sizes

        std::cout << "ffmpeg not found, writing " << numOfTimeSteps << " frames (" << width << "x" << height
                  << " px, " << fps << " fps) as Ogg Theora video to " << videoFile << std::endl;
        reportProgress(0);

        videoWriter->Start();
        for (int timeStep = 0; timeStep < numOfTimeSteps; timeStep++)
        {
            animationCallback->loadTimeStep(timeStep);
            windowToImage->Modified();
            videoWriter->Write();
            reportProgress(timeStep + 1);
        }
        videoWriter->End();

        if (videoWriter->GetError() != 0)
        {
            std::cerr << "femplot: writing the video failed" << std::endl;
        }
        else
        {
            std::cout << "Video written to " << videoFile << std::endl;
        }
    }

    window->Finalize();
}