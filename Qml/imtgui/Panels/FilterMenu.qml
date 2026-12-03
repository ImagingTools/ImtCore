import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtcolgui 1.0

ControlBase {
    id: filterContainer;
    objectName: "FilterMenu"
    
    decorator: Style.filterPanelDecorator

    z: 1

    heightFromDecorator: true
    
    property bool canResetFilters: true
    property CollectionFilter complexFilter: CollectionFilter {}
    property DocCollectionFilter documentFilter: DocCollectionFilter {}
    property var enabledFilters: ({})
    //! Optional controls of the view placed on the filter row, before the search field (e.g. a view mode switch)
    property Component extraContent: null
    
    signal close()
    signal clear()
    signal filterChanged()
    signal clearAllFilters(bool beQuiet)
    signal filterDependencyAdded(string filterId, string dependsOnFilterId)
    signal filterDelegateLoaded(string filterId)

    property var registeredFilters: ({})
    property var filterDependencies: ({})
    property ListModel filtersModel: ListModel {}
    
    Component.onCompleted: {
        setFilterIsEnabled("ComplexFilter", true)
        setFilterIsEnabled("DocumentFilter", documentFilter !== null)
    }

    onDocumentFilterChanged: {
        setFilterIsEnabled("DocumentFilter", documentFilter !== null)
    }

    function hasActiveFilter(){
        return activeFilterCount() > 0
    }

    function activeFilterCount(){
        let count = 0
        for (let i = 0; i < filtersModel.count; i++){
            if (filtersModel.get(i).item){
                if (filtersModel.get(i).item.isActive){
                    count++
                }
            }
        }

        return count
    }

    function setFilterIsEnabled(filterId, enabled){
        enabledFilters[filterId] = enabled
    }

    function registerFieldFilterDelegate(filterId, filterDelegateComp){
        filtersModel.append({id: filterId, comp:filterDelegateComp})
    }

    // Registers the delegate right after the one with afterFilterId; at the end if there is no such one
    function registerFieldFilterDelegateAfter(filterId, filterDelegateComp, afterFilterId){
        for (let i = 0; i < filtersModel.count; i++){
            if (filtersModel.get(i).id === afterFilterId){
                filtersModel.insert(i + 1, {id: filterId, comp:filterDelegateComp})
                return
            }
        }

        filtersModel.append({id: filterId, comp:filterDelegateComp})
    }

    function removeFieldFilterDelegate(filterId){
        for (let i = 0; i < filtersModel.count; i++){
            if (filtersModel.get(i).id === filterId){
                filtersModel.remove(i)
                return;
            }
        }
    }

    function getFilterDelegate(filterId){
        for (let i = 0; i < filtersModel.count; i++){
            if (filtersModel.get(i).id === filterId){
                return filtersModel.get(i).item
            }
        }

        return null
    }

    function setFilterDelegate(index, item){
        filtersModel.setProperty(index, "item", item)
        filterDelegateLoaded(filtersModel.get(index).id)
    }

    function setFilterDependency(filterId, dependsOnFilterId){
        if (filterId in filterDependencies){
            filterDependencies[filterId].push(dependsOnFilterId)
        }
        else{
            filterDependencies[filterId] = [dependsOnFilterId]
        }

        filterDependencyAdded(filterId, dependsOnFilterId)
    }

    function getDependsOn(filterId){
        if (filterId in filterDependencies){
            return filterDependencies[filterId]
        }

        return []
    }

    function hasDependsOn(filterId, dependsOnFilterId){
        if (filterId in filterDependencies){
            return filterDependencies[filterId].includes(dependsOnFilterId)
        }

        return false
    }
}

