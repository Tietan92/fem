#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Created on Fri May 19 18:40:24 2023

@author: stefan
"""


import os 
from frontendBase import PreprocessorParent, PostprocessorParent
from shm_module import SharedMemoryDouble, SharedMemoryInt
import numpy as np
                
class Preprocessor(PreprocessorParent):
    
    # private attributes ------------------------------------------------------
    
    __specHeatCapacity    = [] # specific heat capacity of the material
    __thermalConductivity = [] # Thermal conductivity of the material
    __massDensity         = [] # Specific Mass of the material
    
    # privatemethods ----------------------------------------------------------  
      
    def __init__(self):
        # Constructor of the preprocessor class. Calls PreprocessorParent(projectName)
        self._PreprocessorParent__importSolversList(["solverLinearHeatConduction2d","solverLinearHeatConduction3d"])    
        
        
    def __checkIfComplete(self):
        # Controls if all the necessary simulation data was already set up.
        
        if self._PreprocessorParent__frequency == []:
            
            raise Exception('Missing Parameter: frequency')
        
        if self._PreprocessorParent__timeEnd == []:
            
            raise Exception('Missing Parameter: timeEnd')
        
        if self._Preprocessor__massDensity == []:
            
            raise Exception('Missing Parameter: massDensity')
        
        if self._Preprocessor__specHeatCapacity == []:
            
            raise Exception('Missing Parameter: specHeatCapacity')
        
        if self._Preprocessor__thermalConductivity == []:
            
            raise Exception('Missing Parameter: thermalConductivity')
        
        for i in range(0,len(self._PreprocessorParent__BoundaryConditions.values)):
            
            if self._PreprocessorParent__BoundaryConditions.values[i] == []:
                
                raise Exception('Boundary Condition is missing:' + str(self._PreprocessorParent__BoundaryConditions.physicalTag[i]))
    
    # public -----------------------------------------------------------------
    
    def setSpecHeatCapacity(self, specHeatCapacity):
        # Sets the specific heat capacity used for the simulation
        
        self.__specHeatCapacity = specHeatCapacity
        
        
    def setThermalConductivity(self, thermalConductivity):
        # Sets the thermal conductivity used in the simulation
        
        self.__thermalConductivity = thermalConductivity
        
        
    def setMassDensity(self, massDensity):
        # Sets the mass density used in the simulation
        
        self.__massDensity = massDensity
        
        
    def setBoundaryCondition(self, physicalTag, boundaryType, temp=0, filmCoeff=0, heatflux=0 ):
        # This function is used to implement boundary conditions for the linear heat conduction problem.
        # The function is making a list out of the input values and call the function
        #PreprocessorParent.setBoundConditionBase` with a the list as a input parameter
        
        if boundaryType == 'Dirichlet':
                
            boundaryTypeID = 1
                
        elif boundaryType == 'Neumann':
                
            boundaryTypeID = 2
                                
        else:
                
            raise Exception('The following boundary type does not exist:_' + boundaryType)
        
        self._PreprocessorParent__setBoundConditionBase(physicalTag, boundaryTypeID, [temp, filmCoeff, heatflux], [1, 0, 1])
        
    
    def setInitialCondition(self,T0):
        # Sets the initial values for the temperature field of the simulation.
        # Calls the function `PreprocessorParent.setInitialConditionSkalar`.
        
        self._PreprocessorParent__setInitialConditionBase([T0])
        
                
    def runSolver(self, outputFileName):
        # Checks if all needed requirements are fulfilled, send the simulation data via pipe and runs the solver. 
        # Gives an live output of the simulation progress.
        
        import subprocess
        import time
        
        print("Solver Running...")
        self.__checkIfComplete()
        
        solverPathSplitted = self._PreprocessorParent__solver.split("/")
        solverName = solverPathSplitted[-1]
        solverFolder = ""
        
        for i in range(0,len(solverPathSplitted)-1):
            solverFolder += solverPathSplitted[i] + "/"
        
        args = "cd \u0022" + solverFolder + "\u0022 ; " + " stdbuf -oL -eL " + "./" + solverName + " " +  outputFileName + " " + "\u0022" + os.getcwd() + "\u0022" + " " + self._PreprocessorParent__mesh._Mesh__mshFile
        
        start_time = time.time()
        
        # needed bytes for shared memory:
        # simulation parameters: 7
        # material parameterss:  3
        # initial conditions:    numOfNodes
        # physicalTags:          numOfBoundaries
        # BoundaryTypes:         numOfBoundaries
        # BoundaryValues:        2* numOfBoundaties * numOfTimeSteps
        # film coefficients:     numOfboundaries
        sharedMemoryReservedBytes = 1000 + self._PreprocessorParent__mesh._Mesh__Nodes.numNodes + len(self._PreprocessorParent__BoundaryConditions.physicalTag)*(3+2*self._PreprocessorParent__numOfTimeSteps)
                                    
        SharedMemoryDouble.createSharedMemoryObject("linearHeatConduction2dSharedMemory",sharedMemoryReservedBytes)
        
        parametersDouble = np.array([self._PreprocessorParent__frequency,
                                     self._PreprocessorParent__solverTolerance,
                                     self.__massDensity,
                                     self.__specHeatCapacity,
                                     self.__thermalConductivity])
        
        sharedMemoryParametersDouble = SharedMemoryDouble(5,"sharedMemoryParametersDouble", "linearHeatConduction2dSharedMemory")
        sharedMemoryParametersDouble.write(parametersDouble)
        
        parametersInt = np.array([self._PreprocessorParent__mesh._Mesh__Nodes.numNodes,
                                  self._PreprocessorParent__numOfTimeSteps,
                                  self._PreprocessorParent__mesh._Mesh__PhysicalNames.numPhysicalNames-1,
                                  self._PreprocessorParent__numThreads])
        
        sharedMemoryParametersInt = SharedMemoryInt(4,"sharedMemoryParametersInt", "linearHeatConduction2dSharedMemory")
        sharedMemoryParametersInt.write(parametersInt)
        
        sharedMemoryInitialConditions = SharedMemoryDouble(self._PreprocessorParent__mesh._Mesh__Nodes.numNodes,"sharedMemoryInitialConditions", "linearHeatConduction2dSharedMemory")
        sharedMemoryInitialConditions.write(self._PreprocessorParent__initialValues[0])
        
        sharedMemoryPhysicalTags = SharedMemoryInt(len(self._PreprocessorParent__BoundaryConditions.physicalTag),"sharedMemoryPhysicalTags", "linearHeatConduction2dSharedMemory")
        sharedMemoryPhysicalTags.write(self._PreprocessorParent__BoundaryConditions.physicalTag)
        
        
        sharedMemoryBoundaryTypes = SharedMemoryInt(len(self._PreprocessorParent__BoundaryConditions.physicalTag),"sharedMemoryBoundaryTypes", "linearHeatConduction2dSharedMemory")
        sharedMemoryBoundaryTypes.write(self._PreprocessorParent__BoundaryConditions.boundaryType)
        

        sharedMemoryBoundaryConditions = SharedMemoryDouble(len(self._PreprocessorParent__BoundaryConditions.physicalTag)*2*self._PreprocessorParent__numOfTimeSteps,"sharedMemoryBoundaryConditions", "linearHeatConduction2dSharedMemory")
        
        boundaryConditions = np.zeros([self._PreprocessorParent__numOfTimeSteps,len(self._PreprocessorParent__BoundaryConditions.physicalTag)*2])
        

        for i in range(0,len(self._PreprocessorParent__BoundaryConditions.physicalTag)):
                boundaryConditions[:,i*2]   = self._PreprocessorParent__BoundaryConditions.values[i][0]
                boundaryConditions[:,i*2+1] = self._PreprocessorParent__BoundaryConditions.values[i][2]
                
        sharedMemoryBoundaryConditions.write(boundaryConditions)
        
        sharedMemoryFilmCoeff = SharedMemoryDouble(len(self._PreprocessorParent__BoundaryConditions.physicalTag),"sharedMemoryFilmCoeff", "linearHeatConduction2dSharedMemory")
        
        filmCoeff = np.zeros(len(self._PreprocessorParent__BoundaryConditions.physicalTag))
        
        for i in range(0,len(self._PreprocessorParent__BoundaryConditions.physicalTag)):
            filmCoeff[i] = self._PreprocessorParent__BoundaryConditions.values[i][1]
            
        sharedMemoryFilmCoeff.write(filmCoeff)
            
        process = subprocess.Popen(args, shell=True, stdout=subprocess.PIPE, stdin=subprocess.PIPE, stderr=subprocess.STDOUT)            
                

        while process.poll() is None:
            
            nextline = process.stdout.readline()
            
            if nextline == '':
                
                continue
            
            print(nextline.strip().decode('ascii'))
            
            if nextline.strip().decode('ascii')=="100%":
                
                break

        print("Time needed: " + str(time.time() - start_time) + " seconds")
        
        SharedMemoryDouble.cleanup("linearHeatConduction2dSharedMemory")
        
        
        
class Postprocessor(PostprocessorParent):
    
    # private methods ---------------------------------------------------------
    
    def __init__(self, projectName):
        # Constructor of the Postprocessor class. Calls `PostprocessorParent(projectName)`
        
        super().__init__(projectName)
        
    # public methods ----------------------------------------------------------
     
                
    def plotResults(self,tVal=-1,fps=10):
        # Calls PostprocessorParent.plotResultsBase(fig,ax,PostprocessorParent.outputData,tVal)
        
        self._PostprocessorParent__plotResultsBase(0,tVal,variable=0,fps=fps)

    def writeToVideo(self, var="temperature", fps=10, showGridlines=False, dpi=144, fileName="videoOutput", showInNotebook=False):
        # Writes the animation of the temperature field to "<fileName>.mp4" (relative to the working
        # directory or an absolute path; a given .mp4 extension is optional).
        # var is only there to have the same signature as the linear dynamics frontend:
        # the temperature is the only result of a heat conduction simulation.

        if var != "temperature":

            raise Exception("The variable '" + str(var) + "' is not defined for heat conduction, only 'temperature' is available")

        # A render window opens first: adjust camera and window size, then press Enter.
        # dpi sets the resolution: the video has the window size scaled by dpi/72
        # (dpi=72 -> same pixel size as the window, dpi=144 -> twice as large).
        # showInNotebook=True embeds the finished video in the notebook (see showVideo()).
        # Returns the path of the written video.

        # titleID 0 = "Temperature", variable 0 = temperature, no updated Lagrange plot
        return self._PostprocessorParent__writeToVideoBase(0,0,fps,0,showGridlines,dpi,fileName,showInNotebook)
        
        
