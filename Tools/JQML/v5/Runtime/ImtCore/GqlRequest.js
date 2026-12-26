const { QtObject } = require('../Core/QtObject')
const { defineType } = require('../Core/type')
const { post } = require('./GqlSession')

class GqlRequest extends QtObject {
    setGqlQuery(query, headers){
        this.state = 'Loading'
        let requestId = headers && headers['X-Request-ID'] ? String(headers['X-Request-ID']) : ''
        return post(this, query, headers, (status, text) => {
            // Known before the state changes, like CGqlRequest::replyFinished: several requests may be on their way at once
            this.replyRequestId = requestId
            this.httpStatus = status
            this.state = 'Loading'
            if(status === 401) this.state = 'Unauthorized'
            else if(status === 403) this.state = 'Forbidden'
            else if(status === 200){
                // m_json is set without jsonChanged, like CGqlRequest::replyFinished
                this.$v[GqlRequest.JSON] = text
                if(!text) this.state = 'Error'
                else this.state = 'Ready'
            } else {
                // "Every outcome has to leave Loading"
                this.state = 'Error'
            }
        })
    }

    SetGqlQuery(query, headers){ return this.setGqlQuery(query, headers) }
}

defineType(GqlRequest, {
    props: {
        state: 'string',
        json: 'string',
        replyRequestId: 'string',
        httpStatus: 'int',
    },
})

module.exports = { GqlRequest }
