#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Created on Fri May 19 18:40:24 2023

@author: stefan
"""


import os 
import numpy as np
from frontendBase import PreprocessorParent, PostprocessorParent

           
class Preprocessor(PreprocessorParent):
    
    # private attributes ------------------------------------------------------
    
    __massDensity    = [] # Specific Mass of the material
    __elasticModulus = [] # elastic Modulus of the material
    __poissonRatio   = [] # Poisson Ratio of the material
    
    # privatemethods ----------------------------------------------------------  
      
    def __init__(self):
        # Constructor of the preprocessor class. Calls PreprocessorParent(projectName)
        self._PreprocessorParent__importSolversList(["solverLinearDynamics2d","solverLinearDynamics3d"])    
        
        
    def __checkIfComplete(self):
        # Controls if all the necessary simulation data was already set up.
        
        if self._PreprocessorParent__frequency == []:
            
            raise Exception('Missing Parameter: frequency')
        
        if self._PreprocessorParent__timeEnd == []:
            
            raise Exception('Missing Parameter: timeEnd')
        
        if self._Preprocessor__massDensity == []:
            
            raise Exception('Missing Parameter: massDensity')
        
        if self._Preprocessor__elasticModulus == []:
            
            raise Exception('Missing Parameter: elastic Modulus')
            
        if self._Preprocessor__poissonRatio == []:
                
            raise Exception('Missing Parameter: Poisson Ratio')
        
        for i in range(0,len(self._PreprocessorParent__BoundaryConditions.values)):
            
            if self._PreprocessorParent__BoundaryConditions.values[i] == []:
                
                raise Exception('Boundary Condition is missing:' + str(self._PreprocessorParent__BoundaryConditions.physicalTag[i]))
    
    
    def __getDomainDim(self):
        # Returns the dimension of the domain (2 or 3). It is known after a mesh has been linked.
        
        domainDim = self._PreprocessorParent__domainDim

        # Before linkMesh the attribute is still the initial empty list; afterwards it is
        # a numpy integer (comparing that with [] would raise a ValueError in numpy)
        if isinstance(domainDim, list):

            raise Exception('please link a mesh first')

        return int(domainDim)
    
    
    # public -----------------------------------------------------------------
            
    def setMassDensity(self, massDensity):
        # Sets the mass density used in the simulation
        
        self.__massDensity = massDensity
        
    def setElasticModulus(self, elasticModulus):
         # Sets the  Young Modulus used in the simulation
            
        self.__elasticModulus = elasticModulus
        
    def setPoissonRatio(self, poissonRatio):
        # Sets the  Young Modulus used in the simulation
                
        self.__poissonRatio = poissonRatio
        
        
    def setBoundaryCondition(self, physicalTag, boundaryType, values):
        # This function is used to implement boundary conditions for elastic solids.
        # The function is making a list out of the input values and call the function 
        # `PreprocessorParent.setBoundConditionBase` with a the list as a input parameter
        
            
        if boundaryType == 'velocity' or boundaryType == 'displacement':
                
            boundaryTypeID = 1
                
        elif boundaryType == 'stress':
                
            boundaryTypeID = 2
                
        else:
                
            raise Exception('The following boundary type does not exist:_' + boundaryType)
        

        domainDim = self.__getDomainDim()
        
        if len(values) != domainDim:
            
            raise Exception('boundary condition error: ' + str(domainDim) + ' values expected (one per direction), got ' + str(len(values)))
        
        self._PreprocessorParent__setBoundConditionBase(physicalTag, boundaryType=boundaryTypeID, listValues=values, listValuesDim=[1]*domainDim)
            
    
    def setInitialCondition(self,disp):
        # Sets the initial values for the velocity field of the simulation. 
        # Calls the function `PreprocessorParent.setInitialConditionSkalar`.
        
        domainDim = self.__getDomainDim()
        
        if len(disp) != domainDim:
            
            raise Exception('initial condition error: ' + str(domainDim) + ' velocity components expected, got ' + str(len(disp)))
        
        self._PreprocessorParent__setInitialConditionBase(values=list(disp))
        
                
    def runSolver(self, outputFileName):
        # Checks if all needed requirements are fulfilled, send the simulation data via pipe and runs the solver. 
        # Gives an live output of the simulation progress.
        
        import time
        from shm_module import SharedMemoryDouble, SharedMemoryInt
        
        print("Solver Running...")
        self.__checkIfComplete()
        
        solverPathSplitted = self._PreprocessorParent__solver.split("/")
        solverName = solverPathSplitted[-1]
        solverFolder = ""
        
        for i in range(0,len(solverPathSplitted)-1):
            solverFolder += solverPathSplitted[i] + "/"
        
        args = "cd \u0022" + solverFolder + "\u0022 ; " + " stdbuf -oL -eL " + "./" + solverName + " " +  outputFileName + " " + "\u0022" + os.getcwd() + "\u0022" + " " + self._PreprocessorParent__mesh._Mesh__mshFile
        
        start_time = time.time()
        
        parametersDouble = np.array([self._PreprocessorParent__frequency,
                                     self._PreprocessorParent__solverTolerance,
                                     self.__massDensity,
                                     self.__elasticModulus,
                                     self.__poissonRatio])

        parametersInt = np.array([self._PreprocessorParent__mesh._Mesh__Nodes.numNodes,
                                  self._PreprocessorParent__numOfTimeSteps,
                                  self._PreprocessorParent__mesh._Mesh__PhysicalNames.numPhysicalNames-1,
                                  self._PreprocessorParent__numThreads])
        
        # Initial Conditions
        initialConditions = np.zeros([len(self._PreprocessorParent__initialValues),self._PreprocessorParent__mesh._Mesh__Nodes.numNodes])
        for i in range(0,len(self._PreprocessorParent__initialValues)):
            initialConditions[i] = self._PreprocessorParent__initialValues[i]
        
        # Boundary Conditions
        boundaryConditions = np.zeros([self._PreprocessorParent__numOfTimeSteps,len(self._PreprocessorParent__BoundaryConditions.physicalTag)*self._PreprocessorParent__domainDim])

        for i in range(0,len(self._PreprocessorParent__BoundaryConditions.physicalTag)):
            for j in range(0,self._PreprocessorParent__domainDim):
                boundaryConditions[:,i+len(self._PreprocessorParent__BoundaryConditions.physicalTag)*j]   = self._PreprocessorParent__BoundaryConditions.values[i][j]
                
        sharedMemoryReservedBytes = (parametersDouble.nbytes + 
                                     parametersInt.nbytes + 
                                     initialConditions.nbytes + 
                                     boundaryConditions.nbytes + 
                                     np.array(self._PreprocessorParent__BoundaryConditions.physicalTag).nbytes +
                                     np.array(self._PreprocessorParent__BoundaryConditions.boundaryType).nbytes +
                                     1000) # safety factor
               
        SharedMemoryDouble.createSharedMemoryObject("linearDynamicsSharedMemory",sharedMemoryReservedBytes)
        
        sharedMemoryParametersDouble = SharedMemoryDouble(parametersDouble.size,"sharedMemoryParametersDouble", "linearDynamicsSharedMemory")
        sharedMemoryParametersDouble.write(parametersDouble)
                
        sharedMemoryParametersInt = SharedMemoryInt(parametersInt.size,"sharedMemoryParametersInt", "linearDynamicsSharedMemory")
        sharedMemoryParametersInt.write(parametersInt)
        
        sharedMemoryInitialConditions = SharedMemoryDouble(initialConditions.size,"sharedMemoryInitialConditions", "linearDynamicsSharedMemory")
        sharedMemoryInitialConditions.write(initialConditions)
        
        sharedMemoryPhysicalTags = SharedMemoryInt(len(self._PreprocessorParent__BoundaryConditions.physicalTag),"sharedMemoryPhysicalTags", "linearDynamicsSharedMemory")
        sharedMemoryPhysicalTags.write(self._PreprocessorParent__BoundaryConditions.physicalTag)
        
        sharedMemoryBoundaryTypes = SharedMemoryInt(len(self._PreprocessorParent__BoundaryConditions.physicalTag),"sharedMemoryBoundaryTypes", "linearDynamicsSharedMemory")
        sharedMemoryBoundaryTypes.write(self._PreprocessorParent__BoundaryConditions.boundaryType)
    
        sharedMemoryBoundaryConditions = SharedMemoryDouble(boundaryConditions.size,"sharedMemoryBoundaryConditions", "linearDynamicsSharedMemory")
        sharedMemoryBoundaryConditions.write(boundaryConditions)
        
        self._PreprocessorParent__startSolverSubprocess(args)

        print("Time needed: " + str(time.time() - start_time) + " seconds")
        
        
class Postprocessor(PostprocessorParent):
    
    # private methods ---------------------------------------------------------
    
    def __init__(self, projectName):
        # Constructor of the Postprocessor class. Calls `PostprocessorParent(projectName)`
        
        super().__init__(projectName)
        
    # public methods ----------------------------------------------------------
        
        
    def plotResults(self, var, tVal=-1,fps=10, showGridlines=False):
        # Calls PostprocessorParent.plotResultsBase(fig,ax,PostprocessorParent.outputData,tVal)

        if self._PostprocessorParent__domainDim == 2:
        
            if var == 'sigma_xx':
            
                varInt  = 0
                titleID = 1

            elif var == 'sigma_yy':
            
                varInt  = 2
                titleID = 2
            
            elif var == 'sigma_xy':
            
                varInt  = 1
                titleID = 6
            
            elif var == 'mises':
                
                varInt  = 3
                titleID = 7
            
            else:
    
                raise Exception('The variable name is not defined')

        else:

            if var == 'sigma_xx':
            
                varInt  = 0
                titleID = 1

            elif var == 'sigma_yy':
            
                varInt  = 2
                titleID = 2

            elif var == 'sigma_zz':
            
                varInt  = 5
                titleID = 3

            elif var == 'sigma_yz':
            
                varInt  = 4
                titleID = 4

            elif var == 'sigma_xz':
            
                varInt  = 3
                titleID = 5
            
            elif var == 'sigma_xy':
            
                varInt  = 1
                titleID = 6
            
            elif var == 'mises':
                
                varInt  = 6
                titleID = 7
            
            else:
    
                raise Exception('The variable name is not defined')

        self._PostprocessorParent__plotResultsBase(titleID, tVal,varInt,fps,1,showGridlines)

    def writeToVideo(self, var, fps=10, showGridlines=False, dpi=144, fileName="videoOutput", showInNotebook=False):
        # Writes the animation of the given variable to "<fileName>.mp4" (relative to the working
        # directory or an absolute path; a given .mp4 extension is optional).
        # A render window opens first: adjust camera and window size, then press Enter.
        # dpi sets the resolution: the video has the window size scaled by dpi/72
        # (dpi=72 -> same pixel size as the window, dpi=144 -> twice as large).
        # showInNotebook=True embeds the finished video in the notebook (see showVideo()).
        # Returns the path of the written video.

        if self._PostprocessorParent__domainDim == 2:
        
            if var == 'sigma_xx':
            
                varInt  = 0
                titleID = 1

            elif var == 'sigma_yy':
            
                varInt  = 2
                titleID = 2
            
            elif var == 'sigma_xy':
            
                varInt  = 1
                titleID = 6
            
            elif var == 'mises':
                
                varInt  = 3
                titleID = 7
            
            else:
    
                raise Exception('The variable name is not defined')

        else:

            if var == 'sigma_xx':
            
                varInt  = 0
                titleID = 1

            elif var == 'sigma_yy':
            
                varInt  = 2
                titleID = 2

            elif var == 'sigma_zz':
            
                varInt  = 5
                titleID = 3

            elif var == 'sigma_yz':
            
                varInt  = 4
                titleID = 4

            elif var == 'sigma_xz':
            
                varInt  = 3
                titleID = 5
            
            elif var == 'sigma_xy':
            
                varInt  = 1
                titleID = 6
            
            elif var == 'mises':
                
                varInt  = 6
                titleID = 7
            
            else:
    
                raise Exception('The variable name is not defined')

        return self._PostprocessorParent__writeToVideoBase(titleID,varInt,fps,1,showGridlines,dpi,fileName,showInNotebook)